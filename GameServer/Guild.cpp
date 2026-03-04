#include "pch.h"
#include "Guild.h"

// ============================================================
//  Static member definition
// ============================================================
atomic<uint64> Guild::_nextId{ 1 };

// ============================================================
//  Constructor
// ============================================================
Guild::Guild(uint64 leaderId, const string& leaderName, const string& guildName)
    : _guildId(_nextId.fetch_add(1))
    , _name(guildName)
    , _leaderId(leaderId)
{
    GuildMember leader;
    leader.playerId = leaderId;
    leader.name     = leaderName;
    leader.rank     = GuildRank::Leader;
    _members.push_back(leader);
}

// ============================================================
//  HasMember
// ============================================================
bool Guild::HasMember(uint64 playerId) const
{
    for (const auto& m : _members)
        if (m.playerId == playerId)
            return true;
    return false;
}

// ============================================================
//  AddMember
// ============================================================
bool Guild::AddMember(uint64 playerId, const string& name, GuildRank rank)
{
    if (IsFull() || HasMember(playerId))
        return false;

    GuildMember m;
    m.playerId = playerId;
    m.name     = name;
    m.rank     = rank;
    _members.push_back(m);
    return true;
}

// ============================================================
//  RemoveMember
// ============================================================
bool Guild::RemoveMember(uint64 playerId)
{
    for (auto it = _members.begin(); it != _members.end(); ++it)
    {
        if (it->playerId == playerId)
        {
            bool wasLeader = (playerId == _leaderId);
            _members.erase(it);

            // Promote the first remaining member when leader leaves
            if (wasLeader && !_members.empty())
            {
                _leaderId         = _members[0].playerId;
                _members[0].rank  = GuildRank::Leader;
            }
            return true;
        }
    }
    return false;
}
