#pragma once
#include "GameObject.h"
#include "ItemData.h"
#include "QuestData.h"

struct PlayerStat
{
	int32 hp      = 100;
	int32 maxHp   = 100;
	int32 mp      = 50;    // mana for skill use
	int32 maxMp   = 50;
	int32 attack  = 10;
	int32 defense = 5;
	int32 speed   = 100;
};

class Player : public GameObject
{
public:
	Player();
	virtual ~Player();

	void   SetPlayerId(uint64 id) { _playerId = id; }
	uint64 GetPlayerId() const    { return _playerId; }

	void          SetName(const string& name) { _name = name; }
	const string& GetName() const             { return _name; }

	const PlayerStat& GetStat() const { return _stat; }
	PlayerStat&       GetStat()       { return _stat; }

	// ----- Progression -----
	int32  GetLevel()    const { return _level; }
	void   SetLevel(int32 v)   { _level = v; }

	int32  GetExp()      const { return _exp; }
	void   SetExp(int32 v)     { _exp = v; }
	void   AddExp(int32 v)     { _exp += v; }

	// Returns exp required to advance from `level` to `level+1`
	static int32 LevelUpExpRequired(int32 level) { return level * level * 50; }

	// Consume accumulated exp to level up; returns true if at least one level gained.
	bool TryLevelUp();

	// DB identity (accounts.id) — 0 = not yet persisted
	int64 GetAccountId() const  { return _accountId; }
	void  SetAccountId(int64 v) { _accountId = v; }

	// ----- Gold -----
	int32 GetGold() const      { return _gold; }
	void  SetGold(int32 v)     { _gold = v; }
	void  AddGold(int32 v)     { _gold += v; }
	bool  SpendGold(int32 v)
	{
		if (_gold < v) return false;
		_gold -= v;
		return true;
	}

	// ----- Kill tracking -----
	int32 GetKillCount() const { return _killCount; }
	void  AddKill()            { ++_killCount; }
	void  SetKillCount(int32 v){ _killCount = v; }

	// ----- Guild -----
	uint64 GetGuildId() const      { return _guildId; }
	void   SetGuildId(uint64 id)   { _guildId = id; }

	// ----- Combat -----
	void TakeDamage(int32 damage);
	void Heal(int32 amount);
	bool IsDead() const { return _stat.hp <= 0; }

	// ----- MP -----
	bool UseMp(int32 amount);            // returns false if insufficient
	void RestoreMp(int32 amount);

	// ----- Respawn -----
	static constexpr float RESPAWN_TIME = 10.0f;
	void  StartRespawnTimer() { _waitingRespawn = true; _respawnTimer = RESPAWN_TIME; }
	bool  IsWaitingRespawn()  const { return _waitingRespawn && _respawnTimer > 0.0f; }
	bool  IsRespawnReady()    const { return _waitingRespawn && _respawnTimer <= 0.0f; }
	void  ClearRespawn()            { _waitingRespawn = false; _respawnTimer = 0.0f; }
	float GetRespawnTimer()   const { return _respawnTimer; }

	// ----- Inventory -----
	void AddItem(const ItemInstance& item);
	bool RemoveItem(uint64 instanceId);
	const vector<ItemInstance>& GetInventory() const { return _inventory; }

	// ----- Skill cooldowns -----
	void  SetCooldown(int32 skillId, float seconds) { _skillCooldowns[skillId] = seconds; }
	float GetCooldown(int32 skillId) const;
	bool  IsOnCooldown(int32 skillId) const { return GetCooldown(skillId) > 0.0f; }
	void  UpdateCooldowns(float deltaTime);

	// ----- Quest progress -----
	// Accept a quest (adds to active list); returns false if already active or done
	bool AcceptQuest(int32 questId);

	// Returns pointer to mutable progress (nullptr if not accepted)
	PlayerQuestProgress* FindQuestProgress(int32 questId);
	const PlayerQuestProgress* FindQuestProgress(int32 questId) const;

	const vector<PlayerQuestProgress>& GetQuestList() const { return _quests; }
	vector<PlayerQuestProgress>&       GetQuestList()       { return _quests; }
	void SetQuestList(const vector<PlayerQuestProgress>& list) { _quests = list; }

	// Notify about a monster kill for KillMonster objectives
	// Returns questId of any quest that just completed (-1 if none)
	int32 OnMonsterKilled(int32 monsterType);

	// Check ReachLevel objectives after levelling up
	// Returns questId that just completed (-1 if none)
	int32 CheckLevelQuest();

	void MoveTo(const Vector3& pos);
	void MoveTo(float x, float y, float z);

	void Reset();
	virtual void Update(float deltaTime) override;

private:
	uint64     _playerId = 0;
	string     _name;
	PlayerStat _stat;
	float      _hpRegenTimer   = 0.0f;

	// Respawn state
	float      _respawnTimer   = 0.0f;
	bool       _waitingRespawn = false;

	// Progression
	int32      _level     = 1;
	int32      _exp       = 0;
	int64      _accountId = 0;

	// Economy
	int32      _gold      = 0;

	// PvE stats
	int32      _killCount = 0;

	// Social
	uint64     _guildId   = 0;  // 0 = no guild

	// Inventory
	vector<ItemInstance> _inventory;

	// Skill cooldowns: skillId -> remaining seconds
	unordered_map<int32, float> _skillCooldowns;

	// Quest progress
	vector<PlayerQuestProgress> _quests;
};
