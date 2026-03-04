#include "pch.h"
#include "QuestManager.h"

// ============================================================
//  Singleton
// ============================================================
QuestManager& QuestManager::Instance()
{
    static QuestManager instance;
    return instance;
}

// ============================================================
//  LoadQuests
//  Three hardcoded sample quests covering each objective type.
// ============================================================
void QuestManager::LoadQuests()
{
    // ── Quest 1: Rookie Hunter ────────────────────────────────
    // Kill 5 Normal monsters (monsterType 0)
    {
        QuestTemplate q;
        q.questId          = 1;
        q.name             = "Rookie Hunter";
        q.description      = "Prove yourself by slaying 5 Normal monsters.";
        q.expReward        = 150;
        q.goldReward       = 50;
        q.objective.type   = QuestObjectiveType::KillMonster;
        q.objective.targetId = 0;  // Normal
        q.objective.required = 5;
        _quests[q.questId] = q;
    }

    // ── Quest 2: Elite Slayer ─────────────────────────────────
    // Kill 3 Elite monsters (monsterType 1)
    {
        QuestTemplate q;
        q.questId          = 2;
        q.name             = "Elite Slayer";
        q.description      = "Defeat 3 Elite monsters to earn bonus gold.";
        q.expReward        = 400;
        q.goldReward       = 200;
        q.objective.type   = QuestObjectiveType::KillMonster;
        q.objective.targetId = 1;  // Elite
        q.objective.required = 3;
        _quests[q.questId] = q;
    }

    // ── Quest 3: Rising Star ──────────────────────────────────
    // Reach character level 5
    {
        QuestTemplate q;
        q.questId          = 3;
        q.name             = "Rising Star";
        q.description      = "Reach level 5 to unlock advanced content.";
        q.expReward        = 600;
        q.goldReward       = 300;
        q.objective.type   = QuestObjectiveType::ReachLevel;
        q.objective.targetId = 0;  // unused for ReachLevel
        q.objective.required = 5;  // target level
        _quests[q.questId] = q;
    }

    std::cout << "[QuestManager] Loaded " << _quests.size() << " quests" << std::endl;
}

// ============================================================
//  GetQuest
// ============================================================
const QuestTemplate* QuestManager::GetQuest(int32 questId) const
{
    auto it = _quests.find(questId);
    return (it != _quests.end()) ? &it->second : nullptr;
}
