#include "pch.h"
#include "Monster.h"
#include "GameRoom.h"  // full include only in .cpp to break circular dependency
#include "Player.h"

Monster::Monster()
	: GameObject(GameObjectType::Monster)
{
}

Monster::~Monster()
{
}

// ============================================================
//  SetSpawnPosition
// ============================================================
void Monster::SetSpawnPosition(float x, float y, float z)
{
	_spawnPos = Vector3(x, y, z);
	SetPosition(x, y, z);
}

// ============================================================
//  TakeDamage
//  Caller is responsible for the defense calculation;
//  this method simply subtracts pre-calculated damage from HP.
// ============================================================
void Monster::TakeDamage(int32 damage)
{
	_stat.hp = max(0, _stat.hp - damage);
	// State transition to Dead is handled in Update() on next tick
}

// ============================================================
//  Reset  (called by respawn logic)
// ============================================================
void Monster::Reset()
{
	_stat.hp         = _stat.maxHp;
	_targetPlayerId  = 0;
	_attackCooldown  = 0.0f;
	_scanTimer       = 0.0f;
	_moveBroadcastTimer = 0.0f;
	SetPosition(_spawnPos);
}

// ============================================================
//  TransitionTo
// ============================================================
void Monster::TransitionTo(MonsterState newState)
{
	if (_state == newState)
		return;

	const char* names[] = { "Idle", "Chase", "Return", "Attack", "Dead" };
	std::cout << "[Monster " << _monsterId << "] "
		<< names[static_cast<int>(_state)] << " -> "
		<< names[static_cast<int>(newState)] << std::endl;

	_state = newState;

	// Reset per-state timers on entry
	switch (newState)
	{
	case MonsterState::Idle:
		_targetPlayerId = 0;
		_scanTimer      = 0.0f;
		break;
	case MonsterState::Chase:
		_moveBroadcastTimer = 0.0f;
		break;
	case MonsterState::Return:
		_moveBroadcastTimer = 0.0f;
		_targetPlayerId = 0;
		break;
	case MonsterState::Attack:
		_attackCooldown = 0.0f; // attack immediately on entry
		break;
	case MonsterState::Dead:
		_respawnTimer   = 0.0f;
		_targetPlayerId = 0;
		break;
	default:
		break;
	}
}

// ============================================================
//  MoveToward  — moves position one step toward target
// ============================================================
void Monster::MoveToward(const Vector3& target, float speed, float deltaTime)
{
	Vector3 dir  = target - _position;
	float   dist = _position.DistanceTo(target);

	if (dist < 0.1f)
		return;

	float moveStep = speed * deltaTime;
	if (moveStep >= dist)
	{
		SetPosition(target);
	}
	else
	{
		float ratio = moveStep / dist;
		SetPosition(
			_position.x + dir.x * ratio,
			_position.y,
			_position.z + dir.z * ratio);
	}
}

// ============================================================
//  Update  — FSM dispatch
// ============================================================
void Monster::Update(float deltaTime)
{
	GameObject::Update(deltaTime);

	// Dead-check transition happens here (not inside TakeDamage)
	// so all broadcasts are funnelled through the GameRoom tick.
	if (_stat.hp <= 0 && _state != MonsterState::Dead)
	{
		TransitionTo(MonsterState::Dead);

		if (auto room = _room.lock())
			room->BroadcastMonsterDead(_monsterId);

		return;
	}

	switch (_state)
	{
	case MonsterState::Idle:   UpdateIdle(deltaTime);   break;
	case MonsterState::Chase:  UpdateChase(deltaTime);  break;
	case MonsterState::Return: UpdateReturn(deltaTime); break;
	case MonsterState::Attack: UpdateAttack(deltaTime); break;
	case MonsterState::Dead:   UpdateDead(deltaTime);   break;
	}
}

// ============================================================
//  IDLE — scan for the nearest player every SCAN_INTERVAL
// ============================================================
void Monster::UpdateIdle(float deltaTime)
{
	_scanTimer += deltaTime;
	if (_scanTimer < SCAN_INTERVAL)
		return;
	_scanTimer = 0.0f;

	auto room = _room.lock();
	if (!room)
		return;

	auto target = room->FindNearestPlayer(_position, DETECTION_RANGE);
	if (target)
	{
		_targetPlayerId = target->GetPlayerId();
		TransitionTo(MonsterState::Chase);
	}
}

// ============================================================
//  CHASE — pursue target; broadcast position at MOVE_BROADCAST_INTERVAL
// ============================================================
void Monster::UpdateChase(float deltaTime)
{
	auto room = _room.lock();
	if (!room)
		return;

	// Leash check — too far from spawn
	if (_position.DistanceTo(_spawnPos) > LEASH_RANGE)
	{
		TransitionTo(MonsterState::Return);
		return;
	}

	// Refresh target to the nearest player (handles target leaving room)
	auto target = room->FindNearestPlayer(_position, DETECTION_RANGE * 1.2f);
	if (!target)
	{
		TransitionTo(MonsterState::Return);
		return;
	}
	_targetPlayerId = target->GetPlayerId();

	float dist = _position.DistanceTo(target->GetPosition());

	if (dist <= ATTACK_RANGE)
	{
		TransitionTo(MonsterState::Attack);
		return;
	}

	// Move toward target
	MoveToward(target->GetPosition(), static_cast<float>(_stat.speed), deltaTime);

	// Broadcast movement
	_moveBroadcastTimer += deltaTime;
	if (_moveBroadcastTimer >= MOVE_BROADCAST_INTERVAL)
	{
		_moveBroadcastTimer = 0.0f;
		room->BroadcastMonsterMove(_monsterId, _position.x, _position.y, _position.z);
	}
}

// ============================================================
//  RETURN — walk back to spawn; full heal on arrival
// ============================================================
void Monster::UpdateReturn(float deltaTime)
{
	if (_position.DistanceTo(_spawnPos) <= 10.0f)
	{
		SetPosition(_spawnPos);
		_stat.hp = _stat.maxHp; // full heal on return

		TransitionTo(MonsterState::Idle);

		// Notify clients: monster is back and healed
		if (auto room = _room.lock())
			room->BroadcastMonsterRespawn(_monsterId);

		return;
	}

	// Return at 1.5x normal speed
	float speed = static_cast<float>(_stat.speed) * 1.5f;
	MoveToward(_spawnPos, speed, deltaTime);

	_moveBroadcastTimer += deltaTime;
	if (_moveBroadcastTimer >= MOVE_BROADCAST_INTERVAL)
	{
		_moveBroadcastTimer = 0.0f;
		if (auto room = _room.lock())
			room->BroadcastMonsterMove(_monsterId, _position.x, _position.y, _position.z);
	}
}

// ============================================================
//  ATTACK — deal damage on cooldown; chase if target moves away
// ============================================================
void Monster::UpdateAttack(float deltaTime)
{
	auto room = _room.lock();
	if (!room)
		return;

	auto target = room->FindPlayer(_targetPlayerId);
	if (!target || target->IsDead())
	{
		TransitionTo(MonsterState::Idle);
		return;
	}

	float dist = _position.DistanceTo(target->GetPosition());
	if (dist > ATTACK_RANGE)
	{
		TransitionTo(MonsterState::Chase);
		return;
	}

	_attackCooldown -= deltaTime;
	if (_attackCooldown <= 0.0f)
	{
		_attackCooldown = ATTACK_COOLDOWN_TIME;
		room->MonsterAttackPlayer(_monsterId, _targetPlayerId, _stat.attack);
	}
}

// ============================================================
//  DEAD — wait for respawn timer
// ============================================================
void Monster::UpdateDead(float deltaTime)
{
	_respawnTimer += deltaTime;
	if (_respawnTimer < RESPAWN_TIME)
		return;

	// Respawn
	Reset();
	TransitionTo(MonsterState::Idle);

	if (auto room = _room.lock())
		room->BroadcastMonsterRespawn(_monsterId);
}
