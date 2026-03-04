#pragma once

// Forward declarations
class Player;
struct MonsterTemplate;
enum class MonsterType : uint8;

// ============================================================
//  IDBManager  (Tier 4.4 — MySQL migration skeleton)
//
//  Abstract interface for database persistence.  Both the
//  existing SQLite implementation (DBManager) and the new
//  MySQL stub (DBManagerMySQL) implement this contract so that
//  game-logic code can reference IDBManager* and be switched
//  between backends at startup without any other changes.
//
//  Migration path
//  --------------
//  1. DBManager (current) — SQLite, single-file, in-process.
//  2. DBManagerMySQL (stub) — MySQL Connector/C++ 8.x.
//     Replace the IDBManager* pointer in GameServer.cpp once
//     the MySQL host and credentials are configured.
//
//  To switch at runtime, set the global pointer before calling
//  any handler:
//
//      GDBManager = &DBManagerMySQL::Instance();
//
//  The global pointer is declared in IDBManager.cpp and
//  defaulted to DBManager::Instance().
// ============================================================
class IDBManager
{
public:
    virtual ~IDBManager() = default;

    // ── Lifecycle ──────────────────────────────────────────────
    virtual bool Open(const string& connectionStr) = 0;
    virtual void Close()                           = 0;
    virtual bool IsOpen() const                    = 0;

    // ── Character persistence ──────────────────────────────────
    virtual bool LoadOrCreateCharacter(const string& accountName,
                                        shared_ptr<Player> player) = 0;

    virtual bool SaveCharacter(const shared_ptr<Player>& player) = 0;

    // ── Quest persistence ──────────────────────────────────────
    virtual bool LoadQuestProgress(int64 accountId,
                                    shared_ptr<Player> player) = 0;

    virtual bool SaveQuestProgress(int64 accountId,
                                    int32 questId,
                                    int32 progress,
                                    bool  done) = 0;

    // ── Guild persistence ──────────────────────────────────────
    virtual bool SaveGuild(uint64       guildId,
                            const string& guildName,
                            uint64       leaderId) = 0;

    virtual bool SaveGuildMember(uint64 guildId,
                                  uint64 playerId,
                                  int32  rank) = 0;

    virtual bool RemoveGuildMember(uint64 guildId,
                                    uint64 playerId) = 0;

    // ── Monster templates ──────────────────────────────────────
    virtual bool LoadMonsterTemplates(
        unordered_map<uint8, MonsterTemplate>& outTemplates) = 0;

    virtual bool SaveMonsterTemplates(
        const unordered_map<uint8, MonsterTemplate>& templates) = 0;
};

// ============================================================
//  Global DB manager pointer.
//  Default: DBManager (SQLite).  Swap at startup for MySQL.
//
//  Declared in IDBManager.cpp; #include "IDBManager.h" to use.
// ============================================================
extern IDBManager* GDBManager;
