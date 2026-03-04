#pragma once
#include "GameObject.h"

class GameRoom; // forward declaration to avoid circular include

// ============================================================
//  Monster stats
// ============================================================
struct MonsterStat
{
	int32 hp     = 100;
	int32 maxHp  = 100;
	int32 attack = 15;
	int32 defense = 3;
	int32 speed  = 80;
	int32 exp    = 10;
};

// ============================================================
//  Monster type
// ============================================================
enum class MonsterType : uint8
{
	Normal = 0,
	Elite  = 1,
	Boss   = 2,
};

// ============================================================
//  FSM states
// ============================================================
enum class MonsterState : uint8
{
	Idle   = 0,  // Idle at spawn point; scan for players
	Chase  = 1,  // Moving toward target player
	Return = 2,  // Returning to spawn (target lost / leash exceeded)
	Attack = 3,  // Within attack range; dealing damage on cooldown
	Dead   = 4,  // Dead; waiting for respawn timer
};

// ============================================================
//  Monster
// ============================================================
class Monster : public GameObject
{
public:
	// ----- AI tuning constants -----
	static constexpr float DETECTION_RANGE         = 300.0f; // aggro range
	static constexpr float ATTACK_RANGE            = 20.0f;  // melee range
	static constexpr float LEASH_RANGE             = 600.0f; // max distance from spawn before returning
	static constexpr float ATTACK_COOLDOWN_TIME    = 2.0f;   // seconds between attacks
	static constexpr float RESPAWN_TIME            = 10.0f;  // seconds until respawn after death
	static constexpr float SCAN_INTERVAL           = 0.5f;   // seconds between nearest-player scans
	static constexpr float MOVE_BROADCAST_INTERVAL = 0.2f;   // position broadcast rate (5 Hz)

	Monster();
	virtual ~Monster();

	// ----- Identity -----
	void        SetMonsterId(uint64 id)       { _monsterId = id; }
	uint64      GetMonsterId() const          { return _monsterId; }

	void        SetMonsterType(MonsterType t) { _monsterType = t; }
	MonsterType GetMonsterType() const        { return _monsterType; }

	// ----- Stats -----
	const MonsterStat& GetStat() const  { return _stat; }
	MonsterStat&       GetStat()        { return _stat; }

	// ----- Lifecycle -----
	void SetRoom(weak_ptr<GameRoom> room)         { _room = room; }
	void SetSpawnPosition(float x, float y, float z);

	MonsterState GetState() const { return _state; }

	// damage is already reduced by defense; just subtract from HP
	void TakeDamage(int32 damage);
	bool IsDead() const { return _stat.hp <= 0; }

	void Reset();

	virtual void Update(float deltaTime) override;

private:
	// ----- Identity -----
	uint64      _monsterId   = 0;
	MonsterType _monsterType = MonsterType::Normal;
	MonsterStat _stat;

	// ----- FSM -----
	MonsterState _state          = MonsterState::Idle;
	Vector3      _spawnPos;
	uint64       _targetPlayerId = 0;

	// ----- Timers -----
	float _attackCooldown      = 0.0f;
	float _respawnTimer        = 0.0f;
	float _scanTimer           = 0.0f;
	float _moveBroadcastTimer  = 0.0f;

	// ----- Room reference (weak to avoid circular ownership) -----
	weak_ptr<GameRoom> _room;

	// ----- FSM helpers -----
	void UpdateIdle   (float deltaTime);
	void UpdateChase  (float deltaTime);
	void UpdateReturn (float deltaTime);
	void UpdateAttack (float deltaTime);
	void UpdateDead   (float deltaTime);

	void TransitionTo (MonsterState newState);
	void MoveToward   (const Vector3& target, float speed, float deltaTime);
};
