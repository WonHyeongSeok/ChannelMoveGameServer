#include "pch.h"
#include "AuthTokenManager.h"
#include <random>
#include <sstream>
#include <iomanip>

// ============================================================
//  Singleton
// ============================================================
AuthTokenManager& AuthTokenManager::Instance()
{
    static AuthTokenManager instance;
    return instance;
}

// ============================================================
//  GenerateToken
//  Produces a 32-character hex string from a random 128-bit value.
// ============================================================
string AuthTokenManager::GenerateToken()
{
    static std::mt19937_64 rng(
        static_cast<uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count()));

    uint64_t high = rng();
    uint64_t low  = rng();

    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(16) << high
        << std::setw(16) << low;
    return oss.str();
}

// ============================================================
//  IssueToken
// ============================================================
string AuthTokenManager::IssueToken(uint64 playerId, const string& playerName,
                                     int32 ttlSeconds)
{
    WRITE_LOCK;

    AuthTokenInfo info;
    info.playerId   = playerId;
    info.playerName = playerName;
    info.token      = GenerateToken();
    info.issuedAt   = std::chrono::steady_clock::now();
    info.ttlSeconds = ttlSeconds;

    _tokens[info.token] = info;

    std::cout << "[AuthToken] Issued token for player '" << playerName
        << "' (id=" << playerId << ") TTL=" << ttlSeconds << "s" << std::endl;

    return info.token;
}

// ============================================================
//  StoreToken
//  Pre-registers a token issued by ChannelServer in GS-B so that
//  a channel-moving client can authenticate without hitting LoginServer.
// ============================================================
void AuthTokenManager::StoreToken(const string& token, uint64 playerId, int32 ttlSeconds)
{
    WRITE_LOCK;

    AuthTokenInfo info;
    info.playerId   = playerId;
    info.playerName = "";
    info.token      = token;
    info.issuedAt   = std::chrono::steady_clock::now();
    info.ttlSeconds = ttlSeconds;

    _tokens[token] = info;

    std::cout << "[AuthToken] Stored channel-move token for player " << playerId << std::endl;
}

// ============================================================
//  ConsumeToken
// ============================================================
bool AuthTokenManager::ConsumeToken(const string& token, AuthTokenInfo& outInfo)
{
    WRITE_LOCK;

    auto it = _tokens.find(token);
    if (it == _tokens.end())
    {
        std::cerr << "[AuthToken] Unknown token: " << token << std::endl;
        return false;
    }

    const AuthTokenInfo& info = it->second;
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - info.issuedAt).count();

    if (elapsed > info.ttlSeconds)
    {
        std::cerr << "[AuthToken] Expired token for player '" << info.playerName
            << "' (age=" << elapsed << "s)" << std::endl;
        _tokens.erase(it);
        return false;
    }

    outInfo = info;
    _tokens.erase(it);   // one-time-use

    std::cout << "[AuthToken] Consumed token for player '" << info.playerName << "'" << std::endl;
    return true;
}

// ============================================================
//  PurgeExpired
// ============================================================
void AuthTokenManager::PurgeExpired()
{
    WRITE_LOCK;

    auto now = std::chrono::steady_clock::now();
    int32 purged = 0;

    for (auto it = _tokens.begin(); it != _tokens.end(); )
    {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            now - it->second.issuedAt).count();

        if (elapsed > it->second.ttlSeconds)
        {
            it = _tokens.erase(it);
            ++purged;
        }
        else
        {
            ++it;
        }
    }

    if (purged > 0)
        std::cout << "[AuthToken] Purged " << purged << " expired token(s)" << std::endl;
}
