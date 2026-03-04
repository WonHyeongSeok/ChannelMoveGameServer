#pragma once
#include "QuestData.h"

// ============================================================
//  QuestManager  (singleton)
//
//  Stores all quest templates.  Player-specific progress is
//  stored on the Player object (vector<PlayerQuestProgress>)
//  and persisted via DBManager.
//
//  Call LoadQuests() once at startup.
// ============================================================
class QuestManager
{
public:
    static QuestManager& Instance();

    // Populate hardcoded quest templates
    void LoadQuests();

    // Returns nullptr if questId is not found
    const QuestTemplate* GetQuest(int32 questId) const;

    const unordered_map<int32, QuestTemplate>& GetAllQuests() const
    {
        return _quests;
    }

private:
    QuestManager() = default;

    unordered_map<int32, QuestTemplate> _quests;
};
