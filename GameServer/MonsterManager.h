#pragma once
#include "Monster.h"

class GameRoom;

// ============================================================
//  MonsterTemplate
//  Data-driven stat definition for each MonsterType.
//  Later this can be populated from a DB or JSON file.
// ============================================================
struct MonsterTemplate
{
	string      name;
	MonsterStat baseStat;  // hp, maxHp, attack, defense, speed, exp
};

// ============================================================
//  SpawnPoint
//  One entry in a room's spawn layout.
// ============================================================
struct SpawnPoint
{
	MonsterType type;
	float x, y, z;
};

// ============================================================
//  MonsterManager  (singleton)
//
//  Responsibilities:
//   - Own the MonsterTemplate table (stat definitions per type)
//   - Own the default spawn-point layout (extensible per room later)
//   - Factory: CreateMonster() builds a fully-initialized Monster
//              with stats copied from the matching template
//
//  Usage:
//   auto m = MonsterManager::Instance().CreateMonster(type, x, y, z, room);
// ============================================================
class MonsterManager
{
public:
	// Singleton accessor
	static MonsterManager& Instance();

	// Load hard-coded baseline templates + default spawn points.
	// Called automatically by the constructor.
	void LoadDefaultTemplates();

	// Try to read monster_templates from the DB.
	// If the table is empty, seeds it from current in-memory defaults.
	// Call this after DBManager::Open() at server startup.
	void TryReloadFromDB();

	// Return the stat template for a given type, or nullptr if not found.
	const MonsterTemplate* GetTemplate(MonsterType type) const;

	// Build and fully initialize a Monster from its template.
	// Returns nullptr if no template is registered for the type.
	shared_ptr<Monster> CreateMonster(
		MonsterType            type,
		float                  x, float y, float z,
		weak_ptr<GameRoom>     room);

	// The default per-room spawn layout (room-agnostic for now).
	// GameRoom::SpawnInitialMonsters() iterates this list.
	const vector<SpawnPoint>& GetDefaultSpawnPoints() const
	{
		return _defaultSpawnPoints;
	}

private:
	MonsterManager();  // private ctor — use Instance()

	// Keyed by the underlying uint8 value of MonsterType
	unordered_map<uint8, MonsterTemplate> _templates;
	vector<SpawnPoint>                    _defaultSpawnPoints;
};
