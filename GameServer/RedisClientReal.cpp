#include "pch.h"
#include "RedisClientReal.h"
#include "Logger.h"

// hiredis 헤더는 .cpp에서만 포함 (전방 선언으로 .h는 깨끗하게 유지)
#include <hiredis/hiredis.h>
#include <cstdarg>

// ============================================================
//  Singleton
// ============================================================
RedisClientReal& RedisClientReal::Instance()
{
    static RedisClientReal instance;
    return instance;
}

// ============================================================
//  Connect
//  Redis 서버에 TCP로 연결합니다.
//  타임아웃: 연결 2초, 커맨드 1초
// ============================================================
bool RedisClientReal::Connect(const std::string& host, int port)
{
    WRITE_LOCK;

    _host = host;
    _port = port;

    // 기존 컨텍스트 정리
    if (_ctx)
    {
        redisFree(_ctx);
        _ctx = nullptr;
    }

    // 연결 타임아웃 설정 (2초)
    struct timeval connectTimeout = { 2, 0 };
    _ctx = redisConnectWithTimeout(host.c_str(), port, connectTimeout);

    if (!_ctx || _ctx->err)
    {
        std::string err = _ctx ? _ctx->errstr : "allocation failed";
        LOG_ERROR("[Redis] Connect failed: " << err
                  << "  (" << host << ":" << port << ")");
        if (_ctx) { redisFree(_ctx); _ctx = nullptr; }
        _connected = false;
        return false;
    }

    // 커맨드 타임아웃 설정 (1초)
    struct timeval cmdTimeout = { 1, 0 };
    redisSetTimeout(_ctx, cmdTimeout);

    _connected = true;
    LOG_INFO("[Redis] Connected  " << host << ":" << port);
    return true;
}

// ============================================================
//  IsConnected / IsContextValid
// ============================================================
bool RedisClientReal::IsConnected() const
{
    return _connected && _ctx && !_ctx->err;
}

bool RedisClientReal::IsContextValid() const
{
    return _ctx && !_ctx->err;
}

// ============================================================
//  Reconnect  —  연결 끊김 복구 (락 없음 — 항상 WRITE_LOCK 상태에서 호출됨)
// ============================================================
bool RedisClientReal::Reconnect()
{
    LOG_WARN("[Redis] Reconnecting to " << _host << ":" << _port << " ...");

    if (_ctx)
    {
        redisFree(_ctx);
        _ctx = nullptr;
    }

    struct timeval connectTimeout = { 2, 0 };
    _ctx = redisConnectWithTimeout(_host.c_str(), _port, connectTimeout);

    if (!_ctx || _ctx->err)
    {
        std::string err = _ctx ? _ctx->errstr : "allocation failed";
        LOG_ERROR("[Redis] Reconnect failed: " << err);
        if (_ctx) { redisFree(_ctx); _ctx = nullptr; }
        _connected = false;
        return false;
    }

    struct timeval cmdTimeout = { 1, 0 };
    redisSetTimeout(_ctx, cmdTimeout);

    _connected = true;
    LOG_INFO("[Redis] Reconnected");
    return true;
}

// ============================================================
//  Disconnect  —  명시적 연결 해제 (서버 종료 시)
// ============================================================
void RedisClientReal::Disconnect()
{
    WRITE_LOCK;
    if (_ctx)
    {
        redisFree(_ctx);
        _ctx = nullptr;
    }
    _connected = false;
    LOG_INFO("[Redis] Disconnected");
}

// ============================================================
//  Command  —  내부 커맨드 실행 헬퍼
//
//  1. 커맨드 실행
//  2. 실패(연결 끊김 등) 시 Reconnect() 1회 시도 후 재실행
//  반환된 redisReply*는 호출자가 freeReplyObject()로 해제해야 함
// ============================================================
redisReply* RedisClientReal::Command(const char* fmt, ...)
{
    // va_list 두 벌 준비 (재시도용)
    va_list args1, args2;
    va_start(args1, fmt);
    va_copy(args2, args1);

    redisReply* reply = nullptr;

    if (IsContextValid())
        reply = static_cast<redisReply*>(redisvCommand(_ctx, fmt, args1));

    va_end(args1);

    // 첫 시도 실패 (reply==null이거나 컨텍스트 에러)
    if (!reply || _ctx->err)
    {
        if (Reconnect())
            reply = static_cast<redisReply*>(redisvCommand(_ctx, fmt, args2));
    }

    va_end(args2);
    return reply;
}

// ============================================================
//  Set  —  SET key value EX ttlSeconds
// ============================================================
bool RedisClientReal::Set(const std::string& key,
                           const std::string& value,
                           int ttlSeconds)
{
    WRITE_LOCK;

    redisReply* reply = Command("SET %s %b EX %d",
                                key.c_str(),
                                value.c_str(), value.size(),
                                ttlSeconds);

    if (!reply)
    {
        LOG_ERROR("[Redis] SET failed (null reply)  key=" << key);
        return false;
    }

    bool ok = (reply->type != REDIS_REPLY_ERROR);
    if (!ok)
        LOG_ERROR("[Redis] SET error: " << reply->str << "  key=" << key);

    freeReplyObject(reply);
    return ok;
}

// ============================================================
//  Get  —  GET key
//  반환값: true = 키 존재 및 값 읽기 성공, false = 키 없음/에러
// ============================================================
bool RedisClientReal::Get(const std::string& key, std::string& outValue)
{
    WRITE_LOCK;

    redisReply* reply = Command("GET %s", key.c_str());

    if (!reply)
    {
        LOG_ERROR("[Redis] GET failed (null reply)  key=" << key);
        return false;
    }

    bool found = (reply->type == REDIS_REPLY_STRING);
    if (found)
        outValue.assign(reply->str, reply->len);

    freeReplyObject(reply);
    return found;
}

// ============================================================
//  Del  —  DEL key
// ============================================================
bool RedisClientReal::Del(const std::string& key)
{
    WRITE_LOCK;

    redisReply* reply = Command("DEL %s", key.c_str());

    if (!reply)
    {
        LOG_ERROR("[Redis] DEL failed (null reply)  key=" << key);
        return false;
    }

    // DEL 반환값: 삭제된 키 수 (INTEGER). 0이어도 실패가 아님
    bool ok = (reply->type != REDIS_REPLY_ERROR);
    freeReplyObject(reply);
    return ok;
}

// ============================================================
//  Exists  —  EXISTS key
// ============================================================
bool RedisClientReal::Exists(const std::string& key)
{
    WRITE_LOCK;

    redisReply* reply = Command("EXISTS %s", key.c_str());

    if (!reply)
    {
        LOG_ERROR("[Redis] EXISTS failed (null reply)  key=" << key);
        return false;
    }

    bool exists = (reply->type == REDIS_REPLY_INTEGER && reply->integer > 0);
    freeReplyObject(reply);
    return exists;
}
