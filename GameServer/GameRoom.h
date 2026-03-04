#pragma once
#include "JobQueue.h"
#include "GameObject.h"
#include "Player.h"
#include "Monster.h"
#include "ItemData.h"

class GameSession;
class SpatialGrid;
class InterestManager;

// A world-drop: an item lying on the floor waiting to be picked up
struct WorldDrop
{
	uint64       dropId;
	ItemInstance item;
	Vector3      position;
};

class GameRoom : public JobQueue
{
public:
	GameRoom(int32 roomId);
	virtual ~GameRoom();

	int32 GetRoomId() const { return _roomId; }

	// ---- Player lifecycle ----
	void EnterRoom(shared_ptr<GameSession> session);
	void LeaveRoom(uint64 playerId);

	// ---- Core packet handlers (called via DoAsync) ----
	void HandleLogin (shared_ptr<GameSession> session, string name);
	void HandleMove  (uint64 playerId, float x, float y, float z);
	void HandleAttack(uint64 playerId, uint64 targetId);
	// channel: 0=Normal, 1=Whisper, 2=Party, 3=Global
	void HandleChat  (uint64 playerId, string message, int32 channel = 0, string targetName = "");

	// ---- Zone transfer ----
	void HandleZoneTransfer(shared_ptr<GameSession> session, int32 targetZoneId);
	void HandleZoneEntry   (shared_ptr<GameSession> session,
	                         string zoneName, float spawnX, float spawnY, float spawnZ);

	// ---- Party handlers ----
	void HandlePartyInvite (uint64 playerId, string targetName);
	void HandlePartyRespond(uint64 playerId, bool accept);
	void HandlePartyLeave  (uint64 playerId);

	// ---- Item handlers ----
	void HandlePickupItem(uint64 playerId, uint64 dropId);
	void HandleUseItem   (uint64 playerId, int32 itemId);

	// ---- Skill handler ----
	void HandleUseSkill(uint64 playerId, int32 skillId, uint64 targetId);

	// ---- Quest handlers ----
	void HandleAcceptQuest  (uint64 playerId, int32 questId);
	void HandleCompleteQuest(uint64 playerId, int32 questId, int32 npcId);

	// ---- NPC / Shop handlers ----
	void HandleNpcInteract(uint64 playerId, int32 npcId);
	void HandleShopBuy    (uint64 playerId, int32 npcId, int32 itemId);

	// ---- Guild handlers ----
	void HandleGuildCreate (uint64 playerId, string guildName);
	void HandleGuildInvite (uint64 playerId, string targetName);
	void HandleGuildRespond(uint64 playerId, bool accept);
	void HandleGuildLeave  (uint64 playerId);

	// ---- Ranking handler ----
	void HandleGetRanking(uint64 playerId, int32 sortType, int32 count);

	// ---- Channel system (Tier 5) ----
	void HandleChannelList(shared_ptr<GameSession> session);
	void HandleChannelMove(shared_ptr<GameSession> session, uint32 targetServerId);

	// ---- Broadcast helpers ----
	void Broadcast         (SendBufferRef sendBuffer, uint64 exceptPlayerId = 0);
	void BroadcastToVisible(uint64 playerId, SendBufferRef sendBuffer);

	// ---- Tick update ----
	void Update(float deltaTime);

	// ---- Player utilities ----
	int32                   GetPlayerCount();
	shared_ptr<Player>      FindPlayer (uint64 playerId);
	shared_ptr<GameSession> FindSession(uint64 playerId);

	// =========================================================
	//  Monster API (called from Monster FSM via weak_ptr<GameRoom>)
	// =========================================================
	void SpawnMonster(MonsterType type, float x, float y, float z);
	shared_ptr<Player>  FindNearestPlayer(const Vector3& pos, float maxRange);
	shared_ptr<Monster> FindMonster(uint64 monsterId);
	void MonsterAttackPlayer(uint64 monsterId, uint64 targetPlayerId, int32 rawDamage);
	void BroadcastMonsterMove(uint64 monsterId, float x, float y, float z);
	void BroadcastMonsterDead(uint64 monsterId);
	void BroadcastMonsterRespawn(uint64 monsterId);

private:
	void SpawnInitialMonsters();
	void UpdateMonsters(float deltaTime);
	void CheckPlayerRespawns();
	void RespawnPlayer(uint64 playerId);

	// Award exp to attacker (and party members in room); trigger level-up check
	void AwardExpAndLevelUp(uint64 attackerId, int32 expGain);

	// Spawn item drops on the ground after a monster dies
	void SpawnDrops(const Vector3& position, int32 monsterType);

	int32 _roomId = 0;

	unordered_map<uint64, shared_ptr<Player>>      _players;
	unordered_map<uint64, shared_ptr<GameSession>> _sessions;
	unordered_map<uint64, shared_ptr<Monster>>     _monsters;
	bool _monstersSpawned = false;

	// World drops: items on the floor waiting to be picked up
	unordered_map<uint64, WorldDrop> _worldDrops;
	static atomic<uint64>            _nextDropId;

	shared_ptr<SpatialGrid>     _spatialGrid;
	shared_ptr<InterestManager> _interestManager;

	USE_LOCK;
};
