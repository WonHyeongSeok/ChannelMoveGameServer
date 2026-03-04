#pragma once
#include "NpcData.h"

// ============================================================
//  NpcManager  (singleton)
//
//  Stores all NPC templates.  Loaded once at startup.
//  NPCs themselves are stateless data; interaction logic lives
//  in GameRoom::HandleNpcInteract / HandleShopBuy.
// ============================================================
class NpcManager
{
public:
    static NpcManager& Instance();

    // Populate hardcoded NPC templates
    void LoadNpcs();

    // Returns nullptr if npcId not found
    const NpcTemplate* GetNpc(int32 npcId) const;

    const unordered_map<int32, NpcTemplate>& GetAllNpcs() const
    {
        return _npcs;
    }

private:
    NpcManager() = default;

    unordered_map<int32, NpcTemplate> _npcs;
};
