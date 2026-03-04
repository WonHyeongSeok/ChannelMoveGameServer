#pragma once
#include <chrono>
#include <random>
#include <sstream>
#include <iomanip>

// Per-token record stored by the LoginServer's own token table
// (mirrored to GameServer via shared memory or network message in production)
struct LSTokenInfo
{
    uint64    playerId;
    string    playerName;
    string    token;
    std::chrono::steady_clock::time_point issuedAt;
    int32     ttlSeconds = 60;
};

// ============================================================
//  LSAuthManager  (singleton — LoginServer side)
//
//  Generates auth tokens after DB authentication succeeds.
//  In production, the token would be forwarded to the GameServer
//  via a shared Redis store or an internal TCP bus.
//
//  For this implementation, the token is sent to the client,
//  who then presents it to the GameServer.  The GameServer's
//  AuthTokenManager mirrors the token via the same In-Process
//  singleton (works when LoginServer and GameServer run in the
//  same process or share memory — see notes below).
//
//  Thread-safe via USE_LOCK.
// ============================================================
class LSAuthManager
{
public:
    static LSAuthManager& Instance();

    // Issue a token for a successfully authenticated player.
    string IssueToken(uint64 playerId, const string& playerName, int32 ttl = 60);

    // Check if a token is still live (for internal logging)
    bool IsTokenValid(const string& token) const;

    // Periodic cleanup
    void PurgeExpired();

private:
    LSAuthManager() = default;
    static string GenerateRandom32();

    mutable USE_LOCK;
    unordered_map<string, LSTokenInfo> _tokens;
};
