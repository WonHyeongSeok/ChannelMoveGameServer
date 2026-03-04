#include "pch.h"
#include "RedisClientStub.h"
#include "IRedisClient.h"
#include "Logger.h"

// Global pointer — defaults to stub
IRedisClient* GRedis = &RedisClientStub::Instance();

RedisClientStub& RedisClientStub::Instance()
{
    static RedisClientStub instance;
    return instance;
}

bool RedisClientStub::Connect(const std::string& host, int port)
{
    _connected = true;
    LOG_INFO("[Redis-Stub] Connected (in-memory) host=" << host << " port=" << port);
    return true;
}

bool RedisClientStub::Set(const std::string& key,
                           const std::string& value,
                           int ttlSeconds)
{
    WRITE_LOCK;
    Entry e;
    e.value     = value;
    e.expiresAt = Clock::now() + std::chrono::seconds(ttlSeconds);
    _store[key] = std::move(e);
    return true;
}

bool RedisClientStub::Get(const std::string& key, std::string& outValue)
{
    WRITE_LOCK;  // write lock because we may erase expired entry
    auto it = _store.find(key);
    if (it == _store.end()) return false;
    if (IsExpired(it->second))
    {
        _store.erase(it);
        return false;
    }
    outValue = it->second.value;
    return true;
}

bool RedisClientStub::Del(const std::string& key)
{
    WRITE_LOCK;
    return _store.erase(key) > 0;
}

bool RedisClientStub::Exists(const std::string& key)
{
    WRITE_LOCK;
    auto it = _store.find(key);
    if (it == _store.end()) return false;
    if (IsExpired(it->second))
    {
        _store.erase(it);
        return false;
    }
    return true;
}
