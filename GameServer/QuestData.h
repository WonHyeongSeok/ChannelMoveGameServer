#pragma once

// ============================================================
//  QuestData.h
//  Plain data structures for the quest system.
//  No logic here — kept header-only and dependency-free.
// ============================================================

// What the player must do to advance / finish a quest
enum class QuestObjectiveType : int32
{
    KillMonster = 0,  // kill N monsters of a given monsterType
    CollectItem = 1,  // gather N of a specific itemId
    ReachLevel  = 2,  // attain a minimum character level
};

// A single goal inside a quest (one quest has exactly one objective for simplicity)
struct QuestObjective
{
    QuestObjectiveType type      = QuestObjectiveType::KillMonster;
    int32              targetId  = 0;  // monsterType (0/1/2) or itemId depending on type
    int32              required  = 1;  // how many needed to satisfy the objective
};

// Template (static definition) for a quest — loaded once at startup
struct QuestTemplate
{
    int32         questId     = 0;
    string        name;
    string        description;
    int32         expReward   = 0;
    int32         goldReward  = 0;
    QuestObjective objective;
};

// Per-player runtime progress tracked in memory and persisted to DB
struct PlayerQuestProgress
{
    int32 questId  = 0;
    int32 progress = 0;   // units completed so far (kills, items, etc.)
    bool  accepted = false;
    bool  done     = false;
};
