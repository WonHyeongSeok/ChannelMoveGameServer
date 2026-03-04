#pragma once
#include "Guild.h"

// Pending guild invitation waiting for a response
struct GuildPendingInvite
{
    uint64 guildId;
    uint64 inviterId;
    string inviterName;
};

// ============================================================
//  GuildManager  (singleton)
//
//  Manages all active guilds and pending invitations.
//  Thread-safe: all public methods are guarded by USE_LOCK.
// ============================================================
class GuildManager
{
public:
    static GuildManager& Instance();

    // Create a new guild; leader becomes the sole initial member
    shared_ptr<Guild> CreateGuild(uint64 leaderId, const string& leaderName,
                                  const string& guildName);

    // Look up by guild ID; returns nullptr if not found
    shared_ptr<Guild> FindGuild(uint64 guildId);

    // Return the guild the given player belongs to; nullptr = no guild
    shared_ptr<Guild> FindGuildByPlayer(uint64 playerId);

    // Add player to an existing guild; updates _playerToGuild mapping.
    // Returns false if guild full, doesn't exist, or player already in a guild.
    bool JoinGuild(uint64 playerId, const string& playerName, uint64 guildId);

    // Remove a player from their guild; disbands if no members remain.
    // Returns guildId the player was in (0 if not in any guild).
    uint64 LeaveGuild(uint64 playerId);

    // Disband a guild and unmap all members
    void DisbandGuild(uint64 guildId);

    // ---- Invite bookkeeping ----
    void AddPendingInvite(uint64 inviteeId, const GuildPendingInvite& invite);
    bool GetPendingInvite(uint64 inviteeId, GuildPendingInvite& outInvite) const;
    void ClearPendingInvite(uint64 inviteeId);

private:
    GuildManager() = default;

    USE_LOCK;
    unordered_map<uint64, shared_ptr<Guild>> _guilds;          // guildId  -> Guild
    unordered_map<uint64, uint64>            _playerToGuild;   // playerId -> guildId
    unordered_map<uint64, GuildPendingInvite> _pendingInvites; // inviteeId -> invite
};
