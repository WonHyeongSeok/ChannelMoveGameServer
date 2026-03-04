#pragma once
#include "GameObject.h"   // Vector3

// ============================================================
//  NpcData.h
//  Plain data structures for the NPC system.
// ============================================================

// Roles an NPC can play
enum class NpcType : int32
{
    QuestGiver  = 0,  // gives / accepts completion of one quest
    ShopKeeper  = 1,  // sells items for gold
};

// One item offered by a ShopKeeper NPC
struct ShopItem
{
    int32 itemId = 0;
    int32 price  = 0;  // gold cost per unit
};

// Static definition for an NPC
struct NpcTemplate
{
    int32           npcId    = 0;
    string          name;
    NpcType         type     = NpcType::QuestGiver;
    Vector3         position;   // world position (for proximity checks)

    // QuestGiver: questId this NPC manages (0 = none)
    int32           questId  = 0;

    // ShopKeeper: catalogue
    vector<ShopItem> shopItems;
};
