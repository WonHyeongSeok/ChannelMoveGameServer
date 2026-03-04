#pragma once
#include "IDBManager.h"

// ============================================================
//  DBManagerMySQL  (Tier 4.4 — MySQL migration skeleton)
//
//  Production-grade backend that replaces DBManager (SQLite)
//  once the project is deployed on a real server.
//
//  Dependencies (install via vcpkg)
//  ---------------------------------
//      vcpkg install mysql-connector-cpp:x64-windows
//
//  Connection string format
//  ------------------------
//      "host=127.0.0.1;port=3306;user=gameuser;password=secret;db=gamedb"
//
//  Schema equivalents (MySQL DDL)
//  ------------------------------
//  See DBManagerMySQL.cpp: CreateSchema() for the full CREATE
//  TABLE statements that mirror the SQLite schema.
//
//  Switching to MySQL
//  ------------------
//  In GameServer.cpp, replace:
//      DBManager::Instance().Open("gameserver.db");
//  with:
//      DBManagerMySQL::Instance().Open("host=...;...");
//      GDBManager = &DBManagerMySQL::Instance();
//
//  All game-logic code that calls GDBManager->* will then run
//  against MySQL with no further changes.
// ============================================================
class DBManagerMySQL : public IDBManager
{
public:
    static DBManagerMySQL& Instance();

    // IDBManager overrides
    bool Open(const string& connectionStr) override;
    void Close()                           override;
    bool IsOpen() const                    override;

    // Character persistence
    bool LoadOrCreateCharacter(const string& accountName,
                                shared_ptr<Player> player) override;

    bool SaveCharacter(const shared_ptr<Player>& player) override;

    // Quest persistence
    bool LoadQuestProgress(int64 accountId,
                            shared_ptr<Player> player) override;

    bool SaveQuestProgress(int64 accountId,
                            int32 questId,
                            int32 progress,
                            bool  done) override;

    // Guild persistence
    bool SaveGuild(uint64       guildId,
                    const string& guildName,
                    uint64       leaderId) override;

    bool SaveGuildMember(uint64 guildId,
                          uint64 playerId,
                          int32  rank) override;

    bool RemoveGuildMember(uint64 guildId,
                            uint64 playerId) override;

    // Monster templates
    bool LoadMonsterTemplates(
        unordered_map<uint8, MonsterTemplate>& outTemplates) override;

    bool SaveMonsterTemplates(
        const unordered_map<uint8, MonsterTemplate>& templates) override;

private:
    DBManagerMySQL() = default;
    ~DBManagerMySQL() { Close(); }

    void CreateSchema();

    // Opaque pointer to mysql::Connection (avoid including
    // mysql-connector headers in this public header).
    // Replace void* with mysqlx::Session* once the connector
    // package is installed.
    void* _session = nullptr;  // mysqlx::Session*
    bool  _open    = false;
};
