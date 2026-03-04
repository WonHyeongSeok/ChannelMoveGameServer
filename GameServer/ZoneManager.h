#pragma once
#include "GameObject.h"   // Vector3

class GameRoom;

// ============================================================
//  ZonePortal - inter-zone travel trigger definition
// ============================================================
struct ZonePortal
{
	int32   targetZoneId;   // destination zone ID
	Vector3 triggerPos;     // portal center (world space)
	float   triggerRadius;  // activation radius
	Vector3 spawnPos;       // spawn position in the destination zone
};

// ============================================================
//  ZoneInfo - zone (map) metadata
// ============================================================
struct ZoneInfo
{
	int32              zoneId;
	string             zoneName;
	Vector3            defaultSpawnPos;   // default spawn when entering without a portal
	vector<ZonePortal> portals;
};

// ============================================================
//  ZoneManager - zone metadata registry (singleton)
//
//  Stores zone definitions (ZoneInfo) and portal tables.
//  Room assignment is handled by ZoneShardManager::GetShardForZone(),
//  which picks the least-populated shard automatically.
//
//  GetZoneRoom() is kept for backward compatibility only.
//  DEPRECATED: always prefer ZoneShardManager::GetShardForZone().
// ============================================================
class ZoneManager
{
public:
	static ZoneManager& Instance();

	// Called once at startup (GameServer.cpp)
	void LoadZones();

	// Zone metadata lookup (returns nullptr if unknown zoneId)
	const ZoneInfo* GetZoneInfo(int32 zoneId) const;

	// Spawn position for a player arriving via portal fromZoneId -> targetZoneId
	Vector3 GetPortalSpawn(int32 fromZoneId, int32 targetZoneId) const;

	// Returns targetZoneId if pos is inside a portal trigger in zoneId (-1 if none).
	// Writes the destination spawn position into outSpawnPos.
	int32 CheckPortal(int32 zoneId, const Vector3& pos, Vector3& outSpawnPos) const;

	// DEPRECATED: use ZoneShardManager::Instance().GetShardForZone(zoneId).
	// Creates a single unsharded room — no load balancing. Will be removed in a future version.
	[[deprecated("Use ZoneShardManager::GetShardForZone() for shard-aware room selection.")]]
	shared_ptr<GameRoom> GetZoneRoom(int32 zoneId);

private:
	ZoneManager() = default;

	unordered_map<int32, ZoneInfo> _zones;
};
