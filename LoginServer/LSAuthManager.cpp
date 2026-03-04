#include "pch.h"
#include "../GameServer/Logger.h"
#include "LSAuthManager.h"
#include "../GameServer/AuthTokenManager.h"   // forward token to GameServer

LSAuthManager& LSAuthManager::Instance()
{
    static LSAuthManager inst;
    return inst;
}

string LSAuthManager::GenerateRandom32()
{
    static std::mt19937_64 rng(
        static_cast<uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    uint64_t a = rng(), b = rng();
    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(16) << a << std::setw(16) << b;
    return oss.str();
}

string LSAuthManager::IssueToken(uint64 playerId, const string& playerName, int32 ttl)
{
    WRITE_LOCK;

    LSTokenInfo info;
    info.playerId   = playerId;
    info.playerName = playerName;
    info.token      = GenerateRandom32();
    info.issuedAt   = std::chrono::steady_clock::now();
    info.ttlSeconds = ttl;
    _tokens[info.token] = info;

    // ── Also register the token in the GameServer's AuthTokenManager ──
    // In a single-process deployment (LoginServer + GameServer share memory)
    // this call is sufficient.  In a multi-process setup, replace with a
    // TCP message to the GameServer's internal admin port.
    AuthTokenManager::Instance().IssueToken(playerId, playerName, ttl);

    LOG_INFO("[LSAuth] Issued token for " << playerName << " TTL=" << ttl << "s");
    return info.token;
}

bool LSAuthManager::IsTokenValid(const string& token) const
{
    READ_LOCK;
    auto it = _tokens.find(token);
    if (it == _tokens.end()) return false;
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - it->second.issuedAt).count();
    return elapsed <= it->second.ttlSeconds;
}

void LSAuthManager::PurgeExpired()
{
    WRITE_LOCK;
    auto now = std::chrono::steady_clock::now();
    for (auto it = _tokens.begin(); it != _tokens.end(); )
    {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            now - it->second.issuedAt).count();
        it = (elapsed > it->second.ttlSeconds) ? _tokens.erase(it) : std::next(it);
    }
}
