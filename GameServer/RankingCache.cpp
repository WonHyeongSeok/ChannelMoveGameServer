#include "pch.h"
#include "RankingCache.h"

// ============================================================
//  Singleton
// ============================================================
RankingCache& RankingCache::Instance()
{
    static RankingCache instance;
    return instance;
}

// ============================================================
//  IsValid
//  A slot is valid when:
//    1. It has been populated at least once.
//    2. The data was built for at least as many entries as now
//       requested (requesting fewer entries from a bigger cache
//       is always OK — we just slice).
//    3. The data is younger than RANKING_CACHE_TTL_SECONDS.
// ============================================================
bool RankingCache::IsValid(const CacheSlot& slot, int32 count) const
{
    if (!slot.valid)
        return false;

    // If the caller wants more entries than we cached, rebuild.
    if (count > slot.cachedCount)
        return false;

    auto age = std::chrono::duration_cast<std::chrono::seconds>(
        Clock::now() - slot.builtAt).count();

    return age < RANKING_CACHE_TTL_SECONDS;
}

// ============================================================
//  UpdateRank
//  Delegates to RankingManager and invalidates both caches.
// ============================================================
void RankingCache::UpdateRank(uint64 playerId, const string& name,
                               int32 level, int32 killCount)
{
    RankingManager::Instance().UpdateRank(playerId, name, level, killCount);

    WRITE_LOCK;
    _byLevel.valid = false;
    _byKills.valid = false;
}

// ============================================================
//  GetTopByLevel
// ============================================================
vector<RankEntry> RankingCache::GetTopByLevel(int32 count)
{
    {
        READ_LOCK;
        if (IsValid(_byLevel, count))
        {
            // Slice to requested count (cache may hold more entries).
            auto result = _byLevel.data;
            if (static_cast<int32>(result.size()) > count)
                result.resize(count);
            return result;
        }
    }

    // Cache miss: rebuild under write lock.
    WRITE_LOCK;

    // Double-check after acquiring write lock (another thread may have rebuilt).
    if (IsValid(_byLevel, count))
    {
        auto result = _byLevel.data;
        if (static_cast<int32>(result.size()) > count)
            result.resize(count);
        return result;
    }

    _byLevel.data       = RankingManager::Instance().GetTopByLevel(count);
    _byLevel.builtAt    = Clock::now();
    _byLevel.cachedCount= count;
    _byLevel.valid      = true;

    std::cout << "[RankingCache] Rebuilt level cache ("
        << _byLevel.data.size() << " entries)" << std::endl;

    return _byLevel.data;
}

// ============================================================
//  GetTopByKills
// ============================================================
vector<RankEntry> RankingCache::GetTopByKills(int32 count)
{
    {
        READ_LOCK;
        if (IsValid(_byKills, count))
        {
            auto result = _byKills.data;
            if (static_cast<int32>(result.size()) > count)
                result.resize(count);
            return result;
        }
    }

    WRITE_LOCK;

    if (IsValid(_byKills, count))
    {
        auto result = _byKills.data;
        if (static_cast<int32>(result.size()) > count)
            result.resize(count);
        return result;
    }

    _byKills.data       = RankingManager::Instance().GetTopByKills(count);
    _byKills.builtAt    = Clock::now();
    _byKills.cachedCount= count;
    _byKills.valid      = true;

    std::cout << "[RankingCache] Rebuilt kills cache ("
        << _byKills.data.size() << " entries)" << std::endl;

    return _byKills.data;
}

// ============================================================
//  Invalidate
// ============================================================
void RankingCache::Invalidate()
{
    WRITE_LOCK;
    _byLevel.valid = false;
    _byKills.valid = false;
    std::cout << "[RankingCache] Both caches invalidated" << std::endl;
}
