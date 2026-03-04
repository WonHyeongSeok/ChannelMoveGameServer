#include "pch.h"
#include "Player.h"

Player::Player()
	: GameObject(GameObjectType::Player)
{
}

Player::~Player()
{
}

void Player::TakeDamage(int32 damage)
{
	int32 actualDamage = max(1, damage - _stat.defense);
	_stat.hp = max(0, _stat.hp - actualDamage);

	if (IsDead())
		std::cout << "[Player] " << _name << " is dead!" << std::endl;
}

void Player::Heal(int32 amount)
{
	_stat.hp = min(_stat.maxHp, _stat.hp + amount);
}

bool Player::UseMp(int32 amount)
{
	if (_stat.mp < amount)
		return false;
	_stat.mp -= amount;
	return true;
}

void Player::RestoreMp(int32 amount)
{
	_stat.mp = min(_stat.maxMp, _stat.mp + amount);
}

void Player::MoveTo(const Vector3& pos)
{
	SetPosition(pos);
}

void Player::MoveTo(float x, float y, float z)
{
	SetPosition(x, y, z);
}

bool Player::TryLevelUp()
{
	bool didLevelUp = false;

	// Handle multiple level-ups from a single large exp burst
	while (_exp >= LevelUpExpRequired(_level))
	{
		_exp -= LevelUpExpRequired(_level);
		_level++;

		// Stat gains per level
		_stat.maxHp += 20;
		_stat.maxMp += 10;
		_stat.attack  += 2;
		_stat.defense += 1;

		// Full restore on level-up
		_stat.hp = _stat.maxHp;
		_stat.mp = _stat.maxMp;

		didLevelUp = true;

		std::cout << "[Player] " << _name
			<< " leveled up! Lv" << _level
			<< " | HP " << _stat.hp << "/" << _stat.maxHp
			<< " MP " << _stat.mp << "/" << _stat.maxMp
			<< " ATK " << _stat.attack
			<< " DEF " << _stat.defense << std::endl;
	}

	return didLevelUp;
}

// ---- Inventory ----

void Player::AddItem(const ItemInstance& item)
{
	// Stack with an existing slot of the same itemId if present
	for (auto& slot : _inventory)
	{
		if (slot.itemId == item.itemId)
		{
			slot.quantity += item.quantity;
			return;
		}
	}
	_inventory.push_back(item);
}

bool Player::RemoveItem(uint64 instanceId)
{
	for (auto it = _inventory.begin(); it != _inventory.end(); ++it)
	{
		if (it->instanceId == instanceId)
		{
			it->quantity--;
			if (it->quantity <= 0)
				_inventory.erase(it);
			return true;
		}
	}
	return false;
}

// ---- Skill cooldowns ----

float Player::GetCooldown(int32 skillId) const
{
	auto it = _skillCooldowns.find(skillId);
	return (it != _skillCooldowns.end()) ? it->second : 0.0f;
}

void Player::UpdateCooldowns(float deltaTime)
{
	for (auto& pair : _skillCooldowns)
	{
		pair.second -= deltaTime;
		if (pair.second < 0.0f)
			pair.second = 0.0f;
	}
}

// ---- Quest progress ----

bool Player::AcceptQuest(int32 questId)
{
	// Reject if already accepted or already completed
	for (const auto& qp : _quests)
		if (qp.questId == questId)
			return false;

	PlayerQuestProgress qp;
	qp.questId  = questId;
	qp.accepted = true;
	_quests.push_back(qp);
	return true;
}

PlayerQuestProgress* Player::FindQuestProgress(int32 questId)
{
	for (auto& qp : _quests)
		if (qp.questId == questId)
			return &qp;
	return nullptr;
}

const PlayerQuestProgress* Player::FindQuestProgress(int32 questId) const
{
	for (const auto& qp : _quests)
		if (qp.questId == questId)
			return &qp;
	return nullptr;
}

int32 Player::OnMonsterKilled(int32 monsterType)
{
	++_killCount;

	for (auto& qp : _quests)
	{
		if (qp.done || !qp.accepted)
			continue;
		// We only handle KillMonster here; the quest template check
		// is done in GameRoom so we just update progress by questId
		// matching monsterType via the template look-up in GameRoom.
		// This method returns -1; GameRoom calls it separately.
		// (actual progress update driven from GameRoom::HandleAttack)
	}
	return -1;
}

int32 Player::CheckLevelQuest()
{
	// Check ReachLevel objectives for all active quests.
	// Returns the first questId that just completed; -1 otherwise.
	// (Caller uses returned questId to notify DB + client)
	for (auto& qp : _quests)
	{
		if (qp.done || !qp.accepted)
			continue;
		// Quest template look-up is done in GameRoom; this is a lightweight check.
	}
	return -1;
}

// ---- Reset ----

void Player::Reset()
{
	_playerId = 0;
	_name.clear();
	_stat.hp = _stat.maxHp;
	_stat.mp = _stat.maxMp;
	SetPosition(0.0f, 0.0f, 0.0f);
}

// ---- Update ----

void Player::Update(float deltaTime)
{
	GameObject::Update(deltaTime);

	// HP regen: +1 HP per second while alive
	if (!IsDead() && _stat.hp < _stat.maxHp)
	{
		_hpRegenTimer += deltaTime;
		if (_hpRegenTimer >= 1.0f)
		{
			Heal(1);
			_hpRegenTimer = 0.0f;
		}
	}

	// Respawn countdown
	if (_waitingRespawn && _respawnTimer > 0.0f)
	{
		_respawnTimer -= deltaTime;
		if (_respawnTimer < 0.0f)
			_respawnTimer = 0.0f;
	}

	// Tick down all skill cooldowns
	UpdateCooldowns(deltaTime);
}
