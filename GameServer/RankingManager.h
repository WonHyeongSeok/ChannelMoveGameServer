#pragma once

// One entry in the ranking board
struct RankEntry
{
    uint64 playerId   = 0;
    string playerName;
    int32  level      = 0;
    int32  killCount  = 0;
};

// ============================================================
//  RankingManager  (singleton)
//
//  Maintains an in-memory leaderboard updated whenever a
//  player kills a monster or levels up.
//  Clients can request the top-N list via C_GET_RANKING.
//
//  Thread-safe via USE_LOCK.
// ============================================================
class RankingManager
{
public:
    static RankingManager& Instance();

    // Upsert a player's rank entry (called after kill/level-up)
    void UpdateRank(uint64 playerId, const string& name,
                    int32 level, int32 killCount);

    // Top-N players sorted by level (descending), then kills
    vector<RankEntry> GetTopByLevel(int32 count) const;

    // Top-N players sorted by kill count (descending), then level
    vector<RankEntry> GetTopByKills(int32 count) const;

private:
    RankingManager() = default;

    mutable USE_LOCK;
    unordered_map<uint64, RankEntry> _ranks;  // playerId -> entry
};
