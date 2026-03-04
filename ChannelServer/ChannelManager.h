#pragma once
#include "pch.h"

// ============================================================
//  GameServerEntry
//  Represents a registered GameServer instance.
// ============================================================
struct GameServerEntry
{
    uint32_t serverId    = 0;
    std::string ip;
    uint16_t port        = 0;
    std::string channelName;
    int32_t  currentPlayers = 0;
    int32_t  maxPlayers     = 10;

    bool available() const { return currentPlayers < maxPlayers; }
};

// ============================================================
//  TransferToken
//  One-time token issued to allow a client to join a GS.
// ============================================================
struct TransferToken
{
    std::string token;           // random UUID-like string
    uint32_t    targetServerId;
    uint64_t    playerId;
    std::chrono::steady_clock::time_point expiresAt;

    bool IsExpired() const
    {
        return std::chrono::steady_clock::now() >= expiresAt;
    }
};

// ============================================================
//  ChannelManager  (singleton)
//
//  - Stores the list of registered GameServer instances.
//  - Issues and validates transfer tokens.
//  - Thread-safe via shared_mutex.
// ============================================================
class ChannelManager
{
public:
    static ChannelManager& Instance();

    // ---- GameServer registration ----

    // Called when a GS connects and sends its registration packet.
    void RegisterServer(uint32_t serverId,
                        const std::string& ip,
                        uint16_t port,
                        const std::string& channelName,
                        int32_t maxPlayers);

    // Called when a GS disconnects.
    void UnregisterServer(uint32_t serverId);

    // Update live player count from a GS heartbeat.
    void UpdatePlayerCount(uint32_t serverId, int32_t count);

    // ---- Channel list query ----

    // Returns a snapshot of all registered servers.
    std::vector<GameServerEntry> GetServerList() const;

    // Returns info for one server (nullopt if not found).
    std::optional<GameServerEntry> GetServer(uint32_t serverId) const;

    // ---- Transfer token management ----

    // Create a one-time transfer token (valid for 30 s).
    // Returns the token string.
    std::string IssueTransferToken(uint64_t playerId, uint32_t targetServerId);

    // Validate token and retrieve the associated transfer entry.
    // Returns nullopt if token is invalid or expired.
    std::optional<TransferToken> ConsumeTransferToken(const std::string& token);

    // Remove all expired tokens (called periodically).
    void PurgeExpiredTokens();

private:
    ChannelManager()  = default;
    ~ChannelManager() = default;

    std::string GenerateToken() const;

    mutable std::shared_mutex _rwMutex;

    // serverId -> entry
    std::unordered_map<uint32_t, GameServerEntry> _servers;

    // token string -> TransferToken
    std::unordered_map<std::string, TransferToken> _tokens;
};
