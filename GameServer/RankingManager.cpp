#include "pch.h"
#include "RankingManager.h"

// ============================================================
//  Singleton
// ============================================================
RankingManager& RankingManager::Instance()
{
    static RankingManager instance;
    return instance;
}

// ============================================================
//  UpdateRank
// ============================================================
void RankingManager::UpdateRank(uint64 playerId, const string& name,
                                 int32 level, int32 killCount)
{
    WRITE_LOCK;
    auto& entry      = _ranks[playerId];
    entry.playerId   = playerId;
    entry.playerName = name;
    entry.level      = level;
    entry.killCount  = killCount;
}

// ============================================================
//  GetTopByLevel
// ============================================================
vector<RankEntry> RankingManager::GetTopByLevel(int32 count) const
{
    READ_LOCK;

    vector<RankEntry> all;
    all.reserve(_ranks.size());
    for (const auto& [id, e] : _ranks)
        all.push_back(e);

    std::sort(all.begin(), all.end(), [](const RankEntry& a, const RankEntry& b)
    {
        if (a.level != b.level)
            return a.level > b.level;
        return a.killCount > b.killCount;
    });

    if (count > 0 && static_cast<int32>(all.size()) > count)
        all.resize(static_cast<size_t>(count));

    return all;
}

// ============================================================
//  GetTopByKills
// ============================================================
vector<RankEntry> RankingManager::GetTopByKills(int32 count) const
{
    READ_LOCK;

    vector<RankEntry> all;
    all.reserve(_ranks.size());
    for (const auto& [id, e] : _ranks)
        all.push_back(e);

    std::sort(all.begin(), all.end(), [](const RankEntry& a, const RankEntry& b)
    {
        if (a.killCount != b.killCount)
            return a.killCount > b.killCount;
        return a.level > b.level;
    });

    if (count > 0 && static_cast<int32>(all.size()) > count)
        all.resize(static_cast<size_t>(count));

    return all;
}
