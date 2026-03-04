#pragma once
#include <sqlite3.h>
#include "IDBManager.h"

// Forward declarations — keep this header lightweight
class Player;
struct MonsterTemplate;
enum class MonsterType : uint8;

// ============================================================
//  DBManager  (singleton, SQLite backend)
//
//  Implements the IDBManager interface using SQLite so that
//  game logic can reference IDBManager* and be switched to
//  DBManagerMySQL without any other code changes.
//
//  Schema (Tier 1-3)
//  -----------------
//  accounts          - one row per player name
//  characters        - combat stats, economy, position
//  monster_templates - overridable monster stat table
//  player_quests     - per-player quest progress
//  guilds            - guild metadata
//  guild_members     - guild membership mapping
//
//  Thread safety
//  -------------
//  SQLite is opened in FULLMUTEX (serialized) mode, so concurrent
//  calls from multiple I/O threads are safe.
// ============================================================
class DBManager : public IDBManager
{
public:
	static DBManager& Instance();

	// IDBManager overrides
	bool Open(const string& dbPath = "gameserver.db") override;
	void Close() override;
	bool IsOpen() const override { return _db != nullptr; }

	// Character persistence
	bool LoadOrCreateCharacter(const string& accountName,
	                           shared_ptr<Player> player) override;

	bool SaveCharacter(const shared_ptr<Player>& player) override;

	// Quest persistence
	bool LoadQuestProgress(int64 accountId, shared_ptr<Player> player) override;

	bool SaveQuestProgress(int64 accountId,
	                        int32 questId, int32 progress, bool done) override;

	// Guild persistence
	bool SaveGuild(uint64 guildId, const string& guildName,
	               uint64 leaderId) override;
	bool SaveGuildMember(uint64 guildId, uint64 playerId,
	                     int32 rank) override;
	bool RemoveGuildMember(uint64 guildId, uint64 playerId) override;

	// Monster templates
	bool LoadMonsterTemplates(
	    unordered_map<uint8, MonsterTemplate>& outTemplates) override;

	bool SaveMonsterTemplates(
	    const unordered_map<uint8, MonsterTemplate>& templates) override;

private:
	DBManager() = default;
	~DBManager() { Close(); }

	void CreateSchema();
	void MigrateSchema();  // ALTER TABLE for new columns on existing DBs

	sqlite3* _db = nullptr;
};
