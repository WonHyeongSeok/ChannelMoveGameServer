#include "pch.h"
#include "NpcManager.h"

// ============================================================
//  Singleton
// ============================================================
NpcManager& NpcManager::Instance()
{
    static NpcManager instance;
    return instance;
}

// ============================================================
//  LoadNpcs
//  Three sample NPCs: two quest givers and one shop keeper.
// ============================================================
void NpcManager::LoadNpcs()
{
    // ── NPC 1: Village Elder — gives Quest 1 ─────────────────
    {
        NpcTemplate n;
        n.npcId      = 1;
        n.name       = "Village Elder";
        n.type       = NpcType::QuestGiver;
        n.questId    = 1;              // Rookie Hunter
        n.position   = { 5.0f, 0.0f, 5.0f };
        _npcs[n.npcId] = n;
    }

    // ── NPC 2: Knight Commander — gives Quest 2 ───────────────
    {
        NpcTemplate n;
        n.npcId      = 2;
        n.name       = "Knight Commander";
        n.type       = NpcType::QuestGiver;
        n.questId    = 2;              // Elite Slayer
        n.position   = { -5.0f, 0.0f, 5.0f };
        _npcs[n.npcId] = n;
    }

    // ── NPC 3: Merchant — sells HP/MP potions ────────────────
    {
        NpcTemplate n;
        n.npcId    = 3;
        n.name     = "Merchant";
        n.type     = NpcType::ShopKeeper;
        n.questId  = 0;
        n.position = { 0.0f, 0.0f, 10.0f };

        // itemId 1001 = HP Potion (50g), itemId 1002 = MP Potion (30g)
        n.shopItems.push_back({ 1001, 50 });
        n.shopItems.push_back({ 1002, 30 });

        _npcs[n.npcId] = n;
    }

    std::cout << "[NpcManager] Loaded " << _npcs.size() << " NPCs" << std::endl;
}

// ============================================================
//  GetNpc
// ============================================================
const NpcTemplate* NpcManager::GetNpc(int32 npcId) const
{
    auto it = _npcs.find(npcId);
    return (it != _npcs.end()) ? &it->second : nullptr;
}
