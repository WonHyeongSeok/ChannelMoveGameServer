#include "pch.h"
#include "ChannelManager.h"
#include <algorithm>

// ============================================================
//  Singleton
// ============================================================
ChannelManager& ChannelManager::Instance()
{
    static ChannelManager instance;
    return instance;
}

// ============================================================
//  RegisterServer
// ============================================================
void ChannelManager::RegisterServer(uint32_t serverId,
                                    const std::string& ip,
                                    uint16_t port,
                                    const std::string& channelName,
                                    int32_t maxPlayers)
{
    std::unique_lock lock(_rwMutex);

    GameServerEntry entry;
    entry.serverId     = serverId;
    entry.ip           = ip;
    entry.port         = port;
    entry.channelName  = channelName;
    entry.maxPlayers   = maxPlayers;
    entry.currentPlayers = 0;

    _servers[serverId] = std::move(entry);

    LOG_INFO("ChannelManager: GS registered  id=" << serverId
             << "  ch=" << channelName
             << "  " << ip << ":" << port
             << "  maxPlayers=" << maxPlayers);
}

// ============================================================
//  UnregisterServer
// ============================================================
void ChannelManager::UnregisterServer(uint32_t serverId)
{
    std::unique_lock lock(_rwMutex);
    auto it = _servers.find(serverId);
    if (it != _servers.end())
    {
        LOG_INFO("ChannelManager: GS unregistered  id=" << serverId
                 << "  ch=" << it->second.channelName);
        _servers.erase(it);
    }
}

// ============================================================
//  UpdatePlayerCount
// ============================================================
void ChannelManager::UpdatePlayerCount(uint32_t serverId, int32_t count)
{
    std::unique_lock lock(_rwMutex);
    auto it = _servers.find(serverId);
    if (it != _servers.end())
        it->second.currentPlayers = count;
}

// ============================================================
//  GetServerList
// ============================================================
std::vector<GameServerEntry> ChannelManager::GetServerList() const
{
    std::shared_lock lock(_rwMutex);
    std::vector<GameServerEntry> list;
    list.reserve(_servers.size());
    for (auto& [id, entry] : _servers)
        list.push_back(entry);
    // Sort by serverId so the order is deterministic:
    //   index 0 = GS-A (server_id=1), index 1 = GS-B (server_id=2)
    // This lets DummyClient bounce logic reliably use channels(0) / channels(1).
    std::sort(list.begin(), list.end(),
        [](const GameServerEntry& a, const GameServerEntry& b)
        { return a.serverId < b.serverId; });
    return list;
}

// ============================================================
//  GetServer
// ============================================================
std::optional<GameServerEntry> ChannelManager::GetServer(uint32_t serverId) const
{
    std::shared_lock lock(_rwMutex);
    auto it = _servers.find(serverId);
    if (it == _servers.end())
        return std::nullopt;
    return it->second;
}

// ============================================================
//  IssueTransferToken
// ============================================================
std::string ChannelManager::IssueTransferToken(uint64_t playerId, uint32_t targetServerId)
{
    std::unique_lock lock(_rwMutex);

    TransferToken tok;
    tok.token          = GenerateToken();
    tok.playerId       = playerId;
    tok.targetServerId = targetServerId;
    tok.expiresAt      = std::chrono::steady_clock::now() + std::chrono::seconds(30);

    _tokens[tok.token] = tok;
    return tok.token;
}

// ============================================================
//  ConsumeTransferToken
// ============================================================
std::optional<TransferToken> ChannelManager::ConsumeTransferToken(const std::string& token)
{
    std::unique_lock lock(_rwMutex);
    auto it = _tokens.find(token);
    if (it == _tokens.end())
        return std::nullopt;

    TransferToken tok = it->second;
    _tokens.erase(it);   // consume (one-time use)

    if (tok.IsExpired())
        return std::nullopt;

    return tok;
}

// ============================================================
//  PurgeExpiredTokens
// ============================================================
void ChannelManager::PurgeExpiredTokens()
{
    std::unique_lock lock(_rwMutex);
    auto now = std::chrono::steady_clock::now();
    for (auto it = _tokens.begin(); it != _tokens.end(); )
    {
        if (now >= it->second.expiresAt)
            it = _tokens.erase(it);
        else
            ++it;
    }
}

// ============================================================
//  GenerateToken  — hex-encoded random bytes
// ============================================================
std::string ChannelManager::GenerateToken() const
{
    static std::mt19937_64 rng{ std::random_device{}() };
    std::uniform_int_distribution<uint64_t> dist;
    uint64_t a = dist(rng), b = dist(rng);

    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(16) << a
        << std::setw(16) << b;
    return oss.str();
}
