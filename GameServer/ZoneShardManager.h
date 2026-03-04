#pragma once
#include <unordered_map>
#include <vector>
#include <memory>
#include "Lock.h"

class GameRoom;

// ============================================================
//  ZoneShardManager  (Tier 4.2 — Zone Sharding)
//
//  Manages multiple GameRoom shards per zone so that a single
//  logical zone can hold more concurrent players by spreading
//  them across independent room instances.
//
//  Policy
//  ------
//  * When a player enters a zone, pick the shard with the
//    fewest players that is still below MAX_SHARD_POPULATION.
//  * If every existing shard is full (or none exist), create a
//    new shard automatically.
//  * A shard that becomes empty is kept alive for
//    IDLE_SHARD_KEEP_SECONDS before being removed (so a shard
//    is not thrashed on by brief population drops).
//
//  Integration
//  -----------
//  Replace direct calls to ZoneManager::GetZoneRoom(zoneId)
//  with ZoneShardManager::Instance().GetShardForZone(zoneId)
//  wherever a player is being assigned to a zone room.
// ============================================================

// Maximum players per shard before a new one is spawned.
static constexpr int32 MAX_SHARD_POPULATION = 50;

struct ShardEntry
{
    shared_ptr<GameRoom> room;
    int32                shardIndex = 0;  // local index within the zone
};

class ZoneShardManager
{
public:
    static ZoneShardManager& Instance();

    // Return the best shard for a new player entering zoneId.
    // Creates a new shard if none are available under capacity.
    shared_ptr<GameRoom> GetShardForZone(int32 zoneId);

    // Return all active shards for a zone (for admin / monitoring).
    vector<ShardEntry> GetAllShards(int32 zoneId);

    // Return the number of active shards for a zone.
    int32 ShardCount(int32 zoneId);

    // Called periodically to remove shards that have been empty
    // longer than IDLE_SHARD_KEEP_SECONDS.
    void PruneEmptyShards();

private:
    ZoneShardManager() = default;

    // Create a new shard room for the given zone.
    shared_ptr<GameRoom> CreateShard(int32 zoneId);

    // Helper: count players currently inside a room.
    // Uses the room's public player map via a short job.
    int32 GetPlayerCount(const shared_ptr<GameRoom>& room) const;

    USE_LOCK;

    // zoneId -> ordered list of shards (oldest first)
    unordered_map<int32, vector<ShardEntry>> _shards;

    // Global shard-room ID counter (distinct from regular room IDs)
    // Range: 10000 + to avoid collision with zone room IDs.
    static constexpr int32 SHARD_ROOM_ID_BASE = 10000;
    int32 _nextShardRoomId = SHARD_ROOM_ID_BASE;
};
