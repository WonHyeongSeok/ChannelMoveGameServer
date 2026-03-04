#include "pch.h"
#include "ZoneShardManager.h"
#include "GameRoom.h"

// ============================================================
//  Singleton
// ============================================================
ZoneShardManager& ZoneShardManager::Instance()
{
    static ZoneShardManager instance;
    return instance;
}

// ============================================================
//  GetShardForZone
//  Returns the shard with the fewest players that is still
//  below MAX_SHARD_POPULATION. If every shard is full (or none
//  exist), a brand-new shard is created and returned.
// ============================================================
shared_ptr<GameRoom> ZoneShardManager::GetShardForZone(int32 zoneId)
{
    WRITE_LOCK;

    auto& shards = _shards[zoneId];

    // Find the least-populated shard that has room.
    shared_ptr<GameRoom> best;
    int32 bestCount = INT32_MAX;

    for (auto& entry : shards)
    {
        int32 cnt = GetPlayerCount(entry.room);
        if (cnt < MAX_SHARD_POPULATION && cnt < bestCount)
        {
            bestCount = cnt;
            best      = entry.room;
        }
    }

    if (best)
        return best;

    // All shards full or no shards exist: create a new one.
    return CreateShard(zoneId);
}

// ============================================================
//  GetAllShards
// ============================================================
vector<ShardEntry> ZoneShardManager::GetAllShards(int32 zoneId)
{
    READ_LOCK;
    auto it = _shards.find(zoneId);
    if (it == _shards.end())
        return {};
    return it->second;
}

// ============================================================
//  ShardCount
// ============================================================
int32 ZoneShardManager::ShardCount(int32 zoneId)
{
    READ_LOCK;
    auto it = _shards.find(zoneId);
    if (it == _shards.end())
        return 0;
    return static_cast<int32>(it->second.size());
}

// ============================================================
//  PruneEmptyShards
//  Removes shards that have zero players.
//  Call periodically from a maintenance thread (e.g. every 60 s).
//  The first shard for each zone is always kept alive so there
//  is always a default destination even when the zone is empty.
// ============================================================
void ZoneShardManager::PruneEmptyShards()
{
    WRITE_LOCK;

    int32 pruned = 0;
    for (auto& [zoneId, shards] : _shards)
    {
        if (shards.size() <= 1)
            continue;  // always keep at least one shard

        auto it = shards.begin() + 1;  // never erase index 0
        while (it != shards.end())
        {
            if (GetPlayerCount(it->room) == 0)
            {
                it = shards.erase(it);
                ++pruned;
            }
            else
            {
                ++it;
            }
        }
    }

    if (pruned > 0)
        std::cout << "[ShardMgr] Pruned " << pruned << " empty shard(s)" << std::endl;
}

// ============================================================
//  CreateShard  (internal, caller holds WRITE_LOCK)
// ============================================================
shared_ptr<GameRoom> ZoneShardManager::CreateShard(int32 zoneId)
{
    int32 roomId    = _nextShardRoomId++;
    int32 shardIdx  = static_cast<int32>(_shards[zoneId].size());

    auto room = make_shared<GameRoom>(roomId);

    ShardEntry entry;
    entry.room       = room;
    entry.shardIndex = shardIdx;
    _shards[zoneId].push_back(entry);

    std::cout << "[ShardMgr] Zone " << zoneId
        << " — new shard #" << shardIdx
        << " (roomId=" << roomId << ")" << std::endl;

    return room;
}

// ============================================================
//  GetPlayerCount
//  Reads the room's player count synchronously.
//  GameRoom::GetPlayerCount() is thread-safe by its own lock.
// ============================================================
int32 ZoneShardManager::GetPlayerCount(const shared_ptr<GameRoom>& room) const
{
    if (!room)
        return 0;
    return room->GetPlayerCount();
}
