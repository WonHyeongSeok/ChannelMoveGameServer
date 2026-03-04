#pragma once
#include "IRedisClient.h"
#include "Lock.h"

// ============================================================
//  RedisClientReal  —  hiredis 기반 실제 Redis 클라이언트
//
//  빌드 전 vcpkg 설치 필요:
//    vcpkg install hiredis:x64-windows
//
//  프로젝트 설정:
//    1. [추가 포함 디렉터리]  $(VCPKG_ROOT)\installed\x64-windows\include
//    2. [추가 라이브러리 디렉터리]  $(VCPKG_ROOT)\installed\x64-windows\lib
//    3. [추가 종속성]  hiredis.lib  ws2_32.lib
//
//  활성화 (GameServer.cpp):
//    std::string redisHost = cfg.GetString("redis", "host", "127.0.0.1");
//    int         redisPort = cfg.GetInt   ("redis", "port", 6379);
//    if (RedisClientReal::Instance().Connect(redisHost, redisPort))
//        GRedis = &RedisClientReal::Instance();
// ============================================================

struct redisContext;   // forward — hiredis/hiredis.h 포함 없이 선언

class RedisClientReal : public IRedisClient
{
public:
    static RedisClientReal& Instance();

    // IRedisClient 인터페이스
    bool Connect(const std::string& host, int port) override;
    bool IsConnected() const override;

    bool Set(const std::string& key,
             const std::string& value,
             int ttlSeconds = 120) override;

    bool Get(const std::string& key, std::string& outValue) override;
    bool Del(const std::string& key) override;
    bool Exists(const std::string& key) override;

    // 연결 끊김 시 재연결 시도 (내부 및 외부 모두 사용 가능)
    bool Reconnect();

    // 명시적 연결 해제 (서버 종료 시 호출)
    void Disconnect();

private:
    RedisClientReal() = default;
    ~RedisClientReal() { Disconnect(); }

    // 현재 컨텍스트가 유효한지 검사 (에러 상태·null 체크)
    bool IsContextValid() const;

    // 공통 커맨드 실행 헬퍼: 실패 시 재연결 1회 시도 후 재실행
    // 반환값: redisReply* (호출자가 freeReplyObject 해야 함), 실패 시 nullptr
    struct redisReply* Command(const char* fmt, ...);

    USE_LOCK;

    redisContext* _ctx      = nullptr;
    std::string   _host;
    int           _port     = 6379;
    bool          _connected = false;
};
