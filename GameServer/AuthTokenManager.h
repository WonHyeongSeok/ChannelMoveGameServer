#pragma once
#include <chrono>

// Info stored per issued token
struct AuthTokenInfo
{
    uint64    playerId   = 0;
    string    playerName;
    string    token;
    std::chrono::steady_clock::time_point issuedAt;
    int32     ttlSeconds = 60;  // token expires 60 s after issue
};

// ============================================================
//  AuthTokenManager  (singleton)
//
//  LoginServer calls IssueToken() after successful auth.
//  GameServer calls ConsumeToken() to validate + remove the token.
//
//  Tokens are one-time-use strings (32 hex chars).
//  They expire after ttlSeconds if not consumed.
//
//  Thread-safe via USE_LOCK.
// ============================================================
class AuthTokenManager
{
public:
    static AuthTokenManager& Instance();

    // Generate a new token for the given player.
    // Returns the token string.
    string IssueToken(uint64 playerId, const string& playerName, int32 ttlSeconds = 60);

    // Store an externally-generated token (e.g. from ChannelServer MOVE_NOTIFY).
    // Used by GS-B to pre-authorise an incoming channel-move player.
    void StoreToken(const string& token, uint64 playerId, int32 ttlSeconds = 60);

    // Validate and consume a token.
    // Returns true + fills outInfo if token is valid and not expired.
    // The token is removed immediately after a successful consume (one-time-use).
    bool ConsumeToken(const string& token, AuthTokenInfo& outInfo);

    // Remove expired tokens; call periodically (e.g., once per minute)
    void PurgeExpired();

private:
    AuthTokenManager() = default;

    // Generate a cryptographically weak but unique 32-char hex string
    static string GenerateToken();

    USE_LOCK;
    unordered_map<string, AuthTokenInfo> _tokens;  // token -> info
};
