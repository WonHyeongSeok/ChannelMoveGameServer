#pragma once
#include "IRedisClient.h"
#include "Lock.h"
#include <unordered_map>
#include <chrono>

// ============================================================
//  RedisClientStub  — in-memory Redis replacement for testing
//
//  Stores key-value pairs with TTL in a plain unordered_map.
//  Expired entries are lazily evicted on Get/Exists.
//
//  To activate real Redis (hiredis + redis-plus-plus):
//    1. vcpkg install hiredis redis-plus-plus:x64-windows
//    2. Implement RedisClientReal inheriting IRedisClient
//    3. In GameServer.cpp: GRedis = &RedisClientReal::Instance();
// ============================================================
class RedisClientStub : public IRedisClient
{
public:
    static RedisClientStub& Instance();

    bool Connect(const std::string& host, int port) override;
    bool IsConnected() const override { return _connected; }

    bool Set(const std::string& key,
             const std::string& value,
             int ttlSeconds = 120) override;

    bool Get(const std::string& key, std::string& outValue) override;
    bool Del(const std::string& key) override;
    bool Exists(const std::string& key) override;

private:
    RedisClientStub() = default;

    using Clock     = std::chrono::steady_clock;
    using TimePoint = std::chrono::time_point<Clock>;

    struct Entry
    {
        std::string value;
        TimePoint   expiresAt;
    };

    bool IsExpired(const Entry& e) const
    {
        return Clock::now() > e.expiresAt;
    }

    USE_LOCK;
    std::unordered_map<std::string, Entry> _store;
    bool _connected = false;
};
