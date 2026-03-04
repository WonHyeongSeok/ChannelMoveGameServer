#pragma once
#include <atomic>

// Max members per guild
static constexpr int32 MAX_GUILD_SIZE = 30;

// Rank levels within a guild
enum class GuildRank : int32
{
    Member  = 0,
    Officer = 1,
    Leader  = 2,
};

// One member's record inside a guild
struct GuildMember
{
    uint64    playerId = 0;
    string    name;
    GuildRank rank     = GuildRank::Member;
};

// ============================================================
//  Guild
//  Groups up to MAX_GUILD_SIZE players.
//  Tracks the leader; promotes members[0] when leader leaves.
// ============================================================
class Guild
{
public:
    Guild(uint64 leaderId, const string& leaderName, const string& guildName);

    uint64        GetGuildId()     const { return _guildId; }
    const string& GetName()        const { return _name; }
    uint64        GetLeaderId()    const { return _leaderId; }
    int32         GetMemberCount() const { return static_cast<int32>(_members.size()); }
    bool          IsFull()         const { return GetMemberCount() >= MAX_GUILD_SIZE; }

    bool HasMember(uint64 playerId) const;

    const vector<GuildMember>& GetMembers() const { return _members; }

    // Returns false if full or already a member
    bool AddMember(uint64 playerId, const string& name,
                   GuildRank rank = GuildRank::Member);

    // Returns false if not a member.
    // If the leader leaves, the next remaining member is promoted.
    bool RemoveMember(uint64 playerId);

private:
    uint64              _guildId;
    string              _name;
    uint64              _leaderId;
    vector<GuildMember> _members;

    static atomic<uint64> _nextId;
};
