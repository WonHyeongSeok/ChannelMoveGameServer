#include "pch.h"
#include "DBManager.h"
#include "Player.h"
#include "MonsterManager.h"   // MonsterTemplate, MonsterType

// ============================================================
//  Singleton
// ============================================================
DBManager& DBManager::Instance()
{
	static DBManager instance;
	return instance;
}

// ============================================================
//  Open
// ============================================================
bool DBManager::Open(const string& dbPath)
{
	if (_db)
		return true;  // already open

	int rc = sqlite3_open_v2(
		dbPath.c_str(), &_db,
		SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
		nullptr);

	if (rc != SQLITE_OK)
	{
		std::cerr << "[DB] Failed to open '" << dbPath << "': "
			<< sqlite3_errmsg(_db) << std::endl;
		sqlite3_close(_db);
		_db = nullptr;
		return false;
	}

	// WAL mode: readers don't block writer
	sqlite3_exec(_db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
	// Enforce FK constraints
	sqlite3_exec(_db, "PRAGMA foreign_keys=ON;",  nullptr, nullptr, nullptr);

	CreateSchema();
	MigrateSchema();

	std::cout << "[DB] Opened '" << dbPath << "'" << std::endl;
	return true;
}

// ============================================================
//  Close
// ============================================================
void DBManager::Close()
{
	if (_db)
	{
		sqlite3_close(_db);
		_db = nullptr;
		std::cout << "[DB] Closed" << std::endl;
	}
}

// ============================================================
//  CreateSchema
//  All tables use IF NOT EXISTS — safe to call on every startup.
// ============================================================
void DBManager::CreateSchema()
{
	const char* sql = R"SQL(
		CREATE TABLE IF NOT EXISTS accounts (
			id          INTEGER PRIMARY KEY AUTOINCREMENT,
			name        TEXT    NOT NULL UNIQUE,
			created_at  INTEGER DEFAULT (strftime('%s','now'))
		);

		CREATE TABLE IF NOT EXISTS characters (
			account_id  INTEGER PRIMARY KEY,
			level       INTEGER NOT NULL DEFAULT 1,
			exp         INTEGER NOT NULL DEFAULT 0,
			hp          INTEGER NOT NULL DEFAULT 100,
			max_hp      INTEGER NOT NULL DEFAULT 100,
			mp          INTEGER NOT NULL DEFAULT 50,
			max_mp      INTEGER NOT NULL DEFAULT 50,
			attack      INTEGER NOT NULL DEFAULT 10,
			defense     INTEGER NOT NULL DEFAULT 5,
			speed       INTEGER NOT NULL DEFAULT 100,
			gold        INTEGER NOT NULL DEFAULT 0,
			kill_count  INTEGER NOT NULL DEFAULT 0,
			guild_id    INTEGER NOT NULL DEFAULT 0,
			pos_x       REAL    NOT NULL DEFAULT 0.0,
			pos_y       REAL    NOT NULL DEFAULT 0.0,
			pos_z       REAL    NOT NULL DEFAULT 0.0,
			FOREIGN KEY (account_id) REFERENCES accounts(id)
		);

		CREATE TABLE IF NOT EXISTS monster_templates (
			type_id     INTEGER PRIMARY KEY,
			name        TEXT    NOT NULL,
			hp          INTEGER NOT NULL,
			max_hp      INTEGER NOT NULL,
			attack      INTEGER NOT NULL,
			defense     INTEGER NOT NULL,
			speed       INTEGER NOT NULL,
			exp         INTEGER NOT NULL
		);

		CREATE TABLE IF NOT EXISTS player_quests (
			account_id  INTEGER NOT NULL,
			quest_id    INTEGER NOT NULL,
			progress    INTEGER NOT NULL DEFAULT 0,
			done        INTEGER NOT NULL DEFAULT 0,
			PRIMARY KEY (account_id, quest_id),
			FOREIGN KEY (account_id) REFERENCES accounts(id)
		);

		CREATE TABLE IF NOT EXISTS guilds (
			guild_id    INTEGER PRIMARY KEY,
			name        TEXT    NOT NULL UNIQUE,
			leader_id   INTEGER NOT NULL
		);

		CREATE TABLE IF NOT EXISTS guild_members (
			guild_id    INTEGER NOT NULL,
			player_id   INTEGER NOT NULL,
			rank        INTEGER NOT NULL DEFAULT 0,
			PRIMARY KEY (guild_id, player_id)
		);
	)SQL";

	char* errMsg = nullptr;
	if (sqlite3_exec(_db, sql, nullptr, nullptr, &errMsg) != SQLITE_OK)
	{
		std::cerr << "[DB] Schema error: " << errMsg << std::endl;
		sqlite3_free(errMsg);
	}
}

// ============================================================
//  MigrateSchema
//  Adds new columns to the characters table for existing DBs.
//  SQLite ignores "duplicate column name" errors gracefully.
// ============================================================
void DBManager::MigrateSchema()
{
	// Each ALTER TABLE is allowed to fail silently (column may already exist)
	const char* migrations[] = {
		"ALTER TABLE characters ADD COLUMN mp        INTEGER NOT NULL DEFAULT 50;",
		"ALTER TABLE characters ADD COLUMN max_mp    INTEGER NOT NULL DEFAULT 50;",
		"ALTER TABLE characters ADD COLUMN gold      INTEGER NOT NULL DEFAULT 0;",
		"ALTER TABLE characters ADD COLUMN kill_count INTEGER NOT NULL DEFAULT 0;",
		"ALTER TABLE characters ADD COLUMN guild_id  INTEGER NOT NULL DEFAULT 0;",
	};

	for (const char* sql : migrations)
	{
		// Intentionally ignore the return value — errors are expected when the
		// column already exists (SQLite returns "duplicate column name")
		sqlite3_exec(_db, sql, nullptr, nullptr, nullptr);
	}
}

// ============================================================
//  LoadOrCreateCharacter
// ============================================================
bool DBManager::LoadOrCreateCharacter(const string& accountName,
                                      shared_ptr<Player> player)
{
	if (!_db || !player)
		return false;

	sqlite3_stmt* stmt = nullptr;

	// ── Step 1: upsert account ───────────────────────────────
	{
		const char* sql = "INSERT OR IGNORE INTO accounts (name) VALUES (?);";
		if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
			return false;
		sqlite3_bind_text(stmt, 1, accountName.c_str(), -1, SQLITE_TRANSIENT);
		sqlite3_step(stmt);
		sqlite3_finalize(stmt);
		stmt = nullptr;
	}

	// ── Step 2: read account id ──────────────────────────────
	int64_t accountId = 0;
	{
		const char* sql = "SELECT id FROM accounts WHERE name = ?;";
		if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
			return false;
		sqlite3_bind_text(stmt, 1, accountName.c_str(), -1, SQLITE_TRANSIENT);
		if (sqlite3_step(stmt) == SQLITE_ROW)
			accountId = sqlite3_column_int64(stmt, 0);
		sqlite3_finalize(stmt);
		stmt = nullptr;
	}

	if (accountId == 0)
	{
		std::cerr << "[DB] Could not resolve account id for '" << accountName << "'" << std::endl;
		return false;
	}

	// ── Step 3 & 4: load character or create default ─────────
	{
		const char* loadSql =
			"SELECT level,exp,hp,max_hp,mp,max_mp,attack,defense,speed,"
			"gold,kill_count,guild_id,pos_x,pos_y,pos_z "
			"FROM characters WHERE account_id = ?;";

		if (sqlite3_prepare_v2(_db, loadSql, -1, &stmt, nullptr) != SQLITE_OK)
			return false;
		sqlite3_bind_int64(stmt, 1, accountId);

		if (sqlite3_step(stmt) == SQLITE_ROW)
		{
			player->SetLevel  (sqlite3_column_int   (stmt, 0));
			player->SetExp    (sqlite3_column_int   (stmt, 1));

			auto& stat    = player->GetStat();
			stat.hp       = sqlite3_column_int(stmt, 2);
			stat.maxHp    = sqlite3_column_int(stmt, 3);
			stat.mp       = sqlite3_column_int(stmt, 4);
			stat.maxMp    = sqlite3_column_int(stmt, 5);
			stat.attack   = sqlite3_column_int(stmt, 6);
			stat.defense  = sqlite3_column_int(stmt, 7);
			stat.speed    = sqlite3_column_int(stmt, 8);

			player->SetGold     (sqlite3_column_int  (stmt, 9));
			player->SetKillCount(sqlite3_column_int  (stmt, 10));
			player->SetGuildId  (static_cast<uint64>(sqlite3_column_int64(stmt, 11)));

			float px = static_cast<float>(sqlite3_column_double(stmt, 12));
			float py = static_cast<float>(sqlite3_column_double(stmt, 13));
			float pz = static_cast<float>(sqlite3_column_double(stmt, 14));
			player->MoveTo(px, py, pz);

			sqlite3_finalize(stmt);
			stmt = nullptr;

			std::cout << "[DB] Loaded character '" << accountName
				<< "' [Lv" << player->GetLevel()
				<< " HP " << player->GetStat().hp << "/" << player->GetStat().maxHp
				<< " Gold " << player->GetGold() << "]" << std::endl;
		}
		else
		{
			sqlite3_finalize(stmt);
			stmt = nullptr;

			const char* insertSql = "INSERT INTO characters (account_id) VALUES (?);";
			if (sqlite3_prepare_v2(_db, insertSql, -1, &stmt, nullptr) != SQLITE_OK)
				return false;
			sqlite3_bind_int64(stmt, 1, accountId);
			sqlite3_step(stmt);
			sqlite3_finalize(stmt);
			stmt = nullptr;

			std::cout << "[DB] Created new character '" << accountName << "'" << std::endl;
		}
	}

	player->SetAccountId(accountId);

	// Load quest progress for this account
	LoadQuestProgress(accountId, player);

	return true;
}

// ============================================================
//  SaveCharacter
// ============================================================
bool DBManager::SaveCharacter(const shared_ptr<Player>& player)
{
	if (!_db || !player)
		return false;
	if (player->GetAccountId() == 0)
		return false;

	const char* sql =
		"UPDATE characters SET "
		"level=?, exp=?, hp=?, max_hp=?, mp=?, max_mp=?, "
		"attack=?, defense=?, speed=?, "
		"gold=?, kill_count=?, guild_id=?, "
		"pos_x=?, pos_y=?, pos_z=? "
		"WHERE account_id=?;";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	const auto& stat = player->GetStat();
	const auto& pos  = player->GetPosition();

	sqlite3_bind_int   (stmt,  1, player->GetLevel());
	sqlite3_bind_int   (stmt,  2, player->GetExp());
	sqlite3_bind_int   (stmt,  3, stat.hp);
	sqlite3_bind_int   (stmt,  4, stat.maxHp);
	sqlite3_bind_int   (stmt,  5, stat.mp);
	sqlite3_bind_int   (stmt,  6, stat.maxMp);
	sqlite3_bind_int   (stmt,  7, stat.attack);
	sqlite3_bind_int   (stmt,  8, stat.defense);
	sqlite3_bind_int   (stmt,  9, stat.speed);
	sqlite3_bind_int   (stmt, 10, player->GetGold());
	sqlite3_bind_int   (stmt, 11, player->GetKillCount());
	sqlite3_bind_int64 (stmt, 12, static_cast<int64_t>(player->GetGuildId()));
	sqlite3_bind_double(stmt, 13, pos.x);
	sqlite3_bind_double(stmt, 14, pos.y);
	sqlite3_bind_double(stmt, 15, pos.z);
	sqlite3_bind_int64 (stmt, 16, player->GetAccountId());

	bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
	sqlite3_finalize(stmt);

	if (ok)
		std::cout << "[DB] Saved '" << player->GetName()
			<< "' [Lv" << player->GetLevel()
			<< " Gold " << player->GetGold() << "]" << std::endl;
	else
		std::cerr << "[DB] SaveCharacter failed: " << sqlite3_errmsg(_db) << std::endl;

	return ok;
}

// ============================================================
//  LoadQuestProgress
// ============================================================
bool DBManager::LoadQuestProgress(int64 accountId, shared_ptr<Player> player)
{
	if (!_db || !player)
		return false;

	const char* sql =
		"SELECT quest_id, progress, done "
		"FROM player_quests WHERE account_id = ?;";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	sqlite3_bind_int64(stmt, 1, accountId);

	vector<PlayerQuestProgress> list;
	while (sqlite3_step(stmt) == SQLITE_ROW)
	{
		PlayerQuestProgress qp;
		qp.questId  = sqlite3_column_int(stmt, 0);
		qp.progress = sqlite3_column_int(stmt, 1);
		qp.done     = sqlite3_column_int(stmt, 2) != 0;
		qp.accepted = true;
		list.push_back(qp);
	}
	sqlite3_finalize(stmt);

	player->SetQuestList(list);
	return true;
}

// ============================================================
//  SaveQuestProgress
// ============================================================
bool DBManager::SaveQuestProgress(int64 accountId,
                                   int32 questId, int32 progress, bool done)
{
	if (!_db)
		return false;

	const char* sql =
		"INSERT OR REPLACE INTO player_quests (account_id, quest_id, progress, done) "
		"VALUES (?, ?, ?, ?);";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	sqlite3_bind_int64(stmt, 1, accountId);
	sqlite3_bind_int  (stmt, 2, questId);
	sqlite3_bind_int  (stmt, 3, progress);
	sqlite3_bind_int  (stmt, 4, done ? 1 : 0);

	bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
	sqlite3_finalize(stmt);
	return ok;
}

// ============================================================
//  SaveGuild
// ============================================================
bool DBManager::SaveGuild(uint64 guildId, const string& guildName, uint64 leaderId)
{
	if (!_db)
		return false;

	const char* sql =
		"INSERT OR REPLACE INTO guilds (guild_id, name, leader_id) VALUES (?,?,?);";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(guildId));
	sqlite3_bind_text (stmt, 2, guildName.c_str(), -1, SQLITE_TRANSIENT);
	sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(leaderId));

	bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
	sqlite3_finalize(stmt);
	return ok;
}

// ============================================================
//  SaveGuildMember
// ============================================================
bool DBManager::SaveGuildMember(uint64 guildId, uint64 playerId, int32 rank)
{
	if (!_db)
		return false;

	const char* sql =
		"INSERT OR REPLACE INTO guild_members (guild_id, player_id, rank) VALUES (?,?,?);";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(guildId));
	sqlite3_bind_int64(stmt, 2, static_cast<int64_t>(playerId));
	sqlite3_bind_int  (stmt, 3, rank);

	bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
	sqlite3_finalize(stmt);
	return ok;
}

// ============================================================
//  RemoveGuildMember
// ============================================================
bool DBManager::RemoveGuildMember(uint64 guildId, uint64 playerId)
{
	if (!_db)
		return false;

	const char* sql =
		"DELETE FROM guild_members WHERE guild_id=? AND player_id=?;";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(guildId));
	sqlite3_bind_int64(stmt, 2, static_cast<int64_t>(playerId));

	bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
	sqlite3_finalize(stmt);
	return ok;
}

// ============================================================
//  LoadMonsterTemplates
// ============================================================
bool DBManager::LoadMonsterTemplates(
    unordered_map<uint8, MonsterTemplate>& outTemplates)
{
	if (!_db)
		return false;

	const char* sql =
		"SELECT type_id,name,hp,max_hp,attack,defense,speed,exp "
		"FROM monster_templates;";

	sqlite3_stmt* stmt = nullptr;
	if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		return false;

	int count = 0;
	while (sqlite3_step(stmt) == SQLITE_ROW)
	{
		uint8 typeId = static_cast<uint8>(sqlite3_column_int(stmt, 0));
		MonsterTemplate t;
		t.name             = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
		t.baseStat.hp      = sqlite3_column_int(stmt, 2);
		t.baseStat.maxHp   = sqlite3_column_int(stmt, 3);
		t.baseStat.attack  = sqlite3_column_int(stmt, 4);
		t.baseStat.defense = sqlite3_column_int(stmt, 5);
		t.baseStat.speed   = sqlite3_column_int(stmt, 6);
		t.baseStat.exp     = sqlite3_column_int(stmt, 7);
		outTemplates[typeId] = std::move(t);
		++count;
	}
	sqlite3_finalize(stmt);
	return count > 0;
}

// ============================================================
//  SaveMonsterTemplates
// ============================================================
bool DBManager::SaveMonsterTemplates(
    const unordered_map<uint8, MonsterTemplate>& templates)
{
	if (!_db)
		return false;

	const char* sql =
		"INSERT OR REPLACE INTO monster_templates "
		"(type_id,name,hp,max_hp,attack,defense,speed,exp) "
		"VALUES (?,?,?,?,?,?,?,?);";

	sqlite3_exec(_db, "BEGIN TRANSACTION;", nullptr, nullptr, nullptr);

	sqlite3_stmt* stmt = nullptr;
	bool ok = true;
	for (const auto& [typeId, t] : templates)
	{
		if (sqlite3_prepare_v2(_db, sql, -1, &stmt, nullptr) != SQLITE_OK)
		{ ok = false; break; }

		sqlite3_bind_int   (stmt, 1, typeId);
		sqlite3_bind_text  (stmt, 2, t.name.c_str(), -1, SQLITE_TRANSIENT);
		sqlite3_bind_int   (stmt, 3, t.baseStat.hp);
		sqlite3_bind_int   (stmt, 4, t.baseStat.maxHp);
		sqlite3_bind_int   (stmt, 5, t.baseStat.attack);
		sqlite3_bind_int   (stmt, 6, t.baseStat.defense);
		sqlite3_bind_int   (stmt, 7, t.baseStat.speed);
		sqlite3_bind_int   (stmt, 8, t.baseStat.exp);

		ok = (sqlite3_step(stmt) == SQLITE_DONE);
		sqlite3_finalize(stmt);
		stmt = nullptr;

		if (!ok) break;
	}

	sqlite3_exec(_db, ok ? "COMMIT;" : "ROLLBACK;", nullptr, nullptr, nullptr);

	if (ok)
		std::cout << "[DB] Seeded " << templates.size()
			<< " monster templates" << std::endl;

	return ok;
}
