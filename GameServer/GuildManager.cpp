#include "pch.h"
#include "GuildManager.h"

// ============================================================
//  Singleton
// ============================================================
GuildManager& GuildManager::Instance()
{
    static GuildManager instance;
    return instance;
}

// ============================================================
//  CreateGuild
// ============================================================
shared_ptr<Guild> GuildManager::CreateGuild(uint64 leaderId,
                                             const string& leaderName,
                                             const string& guildName)
{
    WRITE_LOCK;

    // Player must not already be in a guild
    if (_playerToGuild.count(leaderId))
        return nullptr;

    auto guild = make_shared<Guild>(leaderId, leaderName, guildName);
    _guilds[guild->GetGuildId()]     = guild;
    _playerToGuild[leaderId]         = guild->GetGuildId();

    std::cout << "[GuildManager] Guild '" << guildName
        << "' (id=" << guild->GetGuildId()
        << ") created by player " << leaderId << std::endl;

    return guild;
}

// ============================================================
//  FindGuild
// ============================================================
shared_ptr<Guild> GuildManager::FindGuild(uint64 guildId)
{
    READ_LOCK;
    auto it = _guilds.find(guildId);
    return (it != _guilds.end()) ? it->second : nullptr;
}

// ============================================================
//  FindGuildByPlayer
// ============================================================
shared_ptr<Guild> GuildManager::FindGuildByPlayer(uint64 playerId)
{
    READ_LOCK;
    auto mapIt = _playerToGuild.find(playerId);
    if (mapIt == _playerToGuild.end())
        return nullptr;
    auto git = _guilds.find(mapIt->second);
    return (git != _guilds.end()) ? git->second : nullptr;
}

// ============================================================
//  JoinGuild
// ============================================================
bool GuildManager::JoinGuild(uint64 playerId, const string& playerName, uint64 guildId)
{
    WRITE_LOCK;

    if (_playerToGuild.count(playerId))
        return false;   // already in a guild

    auto git = _guilds.find(guildId);
    if (git == _guilds.end())
        return false;

    if (!git->second->AddMember(playerId, playerName))
        return false;   // full or duplicate

    _playerToGuild[playerId] = guildId;

    std::cout << "[GuildManager] Player " << playerId
        << " joined guild " << guildId << std::endl;

    return true;
}

// ============================================================
//  LeaveGuild
// ============================================================
uint64 GuildManager::LeaveGuild(uint64 playerId)
{
    WRITE_LOCK;

    auto mapIt = _playerToGuild.find(playerId);
    if (mapIt == _playerToGuild.end())
        return 0;

    uint64 guildId = mapIt->second;
    _playerToGuild.erase(mapIt);

    auto git = _guilds.find(guildId);
    if (git == _guilds.end())
        return guildId;

    git->second->RemoveMember(playerId);

    if (git->second->GetMemberCount() == 0)
    {
        std::cout << "[GuildManager] Guild " << guildId
            << " disbanded (empty)" << std::endl;
        _guilds.erase(git);
    }

    return guildId;
}

// ============================================================
//  DisbandGuild
// ============================================================
void GuildManager::DisbandGuild(uint64 guildId)
{
    WRITE_LOCK;

    auto git = _guilds.find(guildId);
    if (git == _guilds.end())
        return;

    for (const auto& m : git->second->GetMembers())
        _playerToGuild.erase(m.playerId);

    std::cout << "[GuildManager] Guild " << guildId << " disbanded" << std::endl;
    _guilds.erase(git);
}

// ============================================================
//  Invite bookkeeping
// ============================================================
void GuildManager::AddPendingInvite(uint64 inviteeId, const GuildPendingInvite& invite)
{
    WRITE_LOCK;
    _pendingInvites[inviteeId] = invite;
}

bool GuildManager::GetPendingInvite(uint64 inviteeId, GuildPendingInvite& outInvite) const
{
    READ_LOCK;
    auto it = _pendingInvites.find(inviteeId);
    if (it == _pendingInvites.end())
        return false;
    outInvite = it->second;
    return true;
}

void GuildManager::ClearPendingInvite(uint64 inviteeId)
{
    WRITE_LOCK;
    _pendingInvites.erase(inviteeId);
}
