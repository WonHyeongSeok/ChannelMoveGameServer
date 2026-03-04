#pragma once
#include <string>

// ============================================================
//  IRedisClient  — abstract Redis interface
//
//  Used for caching player character data during channel moves.
//
//  Key schema:
//    "player:{playerId}:cache"  -> serialized character JSON
//    TTL: 120 seconds (player must reconnect within 2 minutes)
//
//  Switching to real Redis:
//    Replace GRedis = &RedisClientStub::Instance()
//    with    GRedis = &RedisClientReal::Instance()
//    after calling RedisClientReal::Instance().Connect("127.0.0.1", 6379)
// ============================================================
class IRedisClient
{
public:
    virtual ~IRedisClient() = default;

    virtual bool Connect(const std::string& host, int port) = 0;
    virtual bool IsConnected() const = 0;

    // SET key value EX ttlSeconds
    virtual bool Set(const std::string& key,
                     const std::string& value,
                     int ttlSeconds = 120) = 0;

    // GET key -> value (returns false if key missing / expired)
    virtual bool Get(const std::string& key, std::string& outValue) = 0;

    // DEL key
    virtual bool Del(const std::string& key) = 0;

    // EXISTS key
    virtual bool Exists(const std::string& key) = 0;
};

// Global pointer — defaults to RedisClientStub
extern IRedisClient* GRedis;
