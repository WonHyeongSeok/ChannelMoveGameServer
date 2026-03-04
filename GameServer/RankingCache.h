#pragma once
#include <chrono>
#include <vector>
#include "Lock.h"
#include "RankingManager.h"

// ============================================================
//  RankingCache  (Tier 4.3 — Ranking Cache with TTL)
//
//  Wraps RankingManager with a short-lived in-memory cache so
//  that C_GET_RANKING requests served within the TTL window do
//  not re-sort the entire leaderboard on every call.
//
//  Cache policy
//  ------------
//  * Two separate caches: one for "sort by level", one for
//    "sort by kills".  Each cache stores the last computed
//    result together with the timestamp at which it was built.
//  * If a request arrives within CACHE_TTL_SECONDS of the last
//    build, the cached snapshot is returned immediately.
//  * Otherwise RankingManager::GetTopByLevel / GetTopByKills is
//    called, the result cached, and the fresh snapshot returned.
//  * UpdateRank() delegates to RankingManager and optionally
//    invalidates both caches so a mutation is visible on the
//    next request even before the TTL expires.
//
//  Thread safety
//  -------------
//  All public methods are guarded by USE_LOCK.
// ============================================================

// How many seconds the cached snapshot is considered fresh.
static constexpr int32 RANKING_CACHE_TTL_SECONDS = 30;

class RankingCache
{
public:
    static RankingCache& Instance();

    // Upsert a player's entry.  Invalidates both cache snapshots
    // so the next GetTop* call rebuilds the list immediately.
    void UpdateRank(uint64 playerId, const string& name,
                    int32 level, int32 killCount);

    // Return cached top-N by level, rebuilding if stale.
    vector<RankEntry> GetTopByLevel(int32 count);

    // Return cached top-N by kills, rebuilding if stale.
    vector<RankEntry> GetTopByKills(int32 count);

    // Force-invalidate both caches (e.g. on server startup).
    void Invalidate();

private:
    RankingCache() = default;

    using Clock     = std::chrono::steady_clock;
    using TimePoint = std::chrono::time_point<Clock>;

    // One cache slot.
    struct CacheSlot
    {
        vector<RankEntry> data;
        TimePoint         builtAt;
        int32             cachedCount = 0;  // count used when cache was built
        bool              valid       = false;
    };

    // Returns true when the slot is still within TTL and was built
    // with a count >= the requested count.
    bool IsValid(const CacheSlot& slot, int32 count) const;

    mutable USE_LOCK;

    CacheSlot _byLevel;
    CacheSlot _byKills;
};
