#include "pch.h"
#include "ZoneManager.h"
#include "GameRoom.h"
#include "RoomManager.h"

ZoneManager& ZoneManager::Instance()
{
	static ZoneManager instance;
	return instance;
}

// ============================================================
//  LoadZones — 하드코딩된 존 테이블 초기화
//
//  Zone 1: Greenleaf Town  (안전 마을)
//  Zone 2: Darkwood Forest (일반 사냥터)
//  Zone 3: Dragon's Lair   (고난이도 던전)
//
//  포탈 좌표는 (triggerPos ± triggerRadius) 범위에 진입하면
//  ZoneManager::CheckPortal() 이 targetZoneId 를 반환합니다.
// ============================================================
void ZoneManager::LoadZones()
{
	// ─── Zone 1: Greenleaf Town ───────────────────────────────
	{
		ZoneInfo info;
		info.zoneId          = 1;
		info.zoneName        = "Greenleaf Town";
		info.defaultSpawnPos = { 0.f, 0.f, 0.f };

		// 동쪽 입구 → Darkwood Forest
		ZonePortal toForest;
		toForest.targetZoneId  = 2;
		toForest.triggerPos    = { 50.f, 0.f, 0.f };
		toForest.triggerRadius = 5.f;
		toForest.spawnPos      = { -50.f, 0.f, 0.f };  // Forest 서쪽 입구
		info.portals.push_back(toForest);

		_zones[1] = info;
	}

	// ─── Zone 2: Darkwood Forest ─────────────────────────────
	{
		ZoneInfo info;
		info.zoneId          = 2;
		info.zoneName        = "Darkwood Forest";
		info.defaultSpawnPos = { -50.f, 0.f, 0.f };

		// 서쪽 → Town 복귀
		ZonePortal toTown;
		toTown.targetZoneId  = 1;
		toTown.triggerPos    = { -60.f, 0.f, 0.f };
		toTown.triggerRadius = 5.f;
		toTown.spawnPos      = { 45.f, 0.f, 0.f };   // Town 동쪽 입구
		info.portals.push_back(toTown);

		// 동쪽 → Dragon's Lair
		ZonePortal toDungeon;
		toDungeon.targetZoneId  = 3;
		toDungeon.triggerPos    = { 100.f, 0.f, 0.f };
		toDungeon.triggerRadius = 5.f;
		toDungeon.spawnPos      = { 0.f, 0.f, -10.f }; // Dungeon 입구
		info.portals.push_back(toDungeon);

		_zones[2] = info;
	}

	// ─── Zone 3: Dragon's Lair ───────────────────────────────
	{
		ZoneInfo info;
		info.zoneId          = 3;
		info.zoneName        = "Dragon's Lair";
		info.defaultSpawnPos = { 0.f, 0.f, -10.f };

		// 남쪽 → Forest 복귀
		ZonePortal toForest;
		toForest.targetZoneId  = 2;
		toForest.triggerPos    = { 0.f, 0.f, -20.f };
		toForest.triggerRadius = 5.f;
		toForest.spawnPos      = { 95.f, 0.f, 0.f };  // Forest 던전 쪽 입구
		info.portals.push_back(toForest);

		_zones[3] = info;
	}

	std::cout << "[ZoneManager] Loaded " << _zones.size() << " zones: "
		<< "Town / Darkwood Forest / Dragon's Lair" << std::endl;
}

// ============================================================
//  GetZoneInfo
// ============================================================
const ZoneInfo* ZoneManager::GetZoneInfo(int32 zoneId) const
{
	auto it = _zones.find(zoneId);
	return (it != _zones.end()) ? &it->second : nullptr;
}

// ============================================================
//  GetZoneRoom — zoneId 를 roomId 로 사용
// ============================================================
shared_ptr<GameRoom> ZoneManager::GetZoneRoom(int32 zoneId)
{
	return GRoomManager->GetOrCreateRoom(zoneId);
}

// ============================================================
//  CheckPortal — pos 가 이 존의 포탈 범위 안인지 검사
// ============================================================
int32 ZoneManager::CheckPortal(int32 zoneId, const Vector3& pos, Vector3& outSpawnPos) const
{
	auto it = _zones.find(zoneId);
	if (it == _zones.end())
		return -1;

	for (const auto& portal : it->second.portals)
	{
		float dist = pos.DistanceTo(portal.triggerPos);
		if (dist <= portal.triggerRadius)
		{
			outSpawnPos = portal.spawnPos;
			return portal.targetZoneId;
		}
	}
	return -1;
}

// ============================================================
//  GetPortalSpawn — fromZoneId → targetZoneId 포탈 스폰 좌표
// ============================================================
Vector3 ZoneManager::GetPortalSpawn(int32 fromZoneId, int32 targetZoneId) const
{
	auto it = _zones.find(fromZoneId);
	if (it == _zones.end())
		return { 0.f, 0.f, 0.f };

	for (const auto& portal : it->second.portals)
	{
		if (portal.targetZoneId == targetZoneId)
			return portal.spawnPos;
	}
	return { 0.f, 0.f, 0.f };
}
