#pragma once
#include <random>
#include "ItemData.h"

// One entry in a monster's loot table
struct MonsterDropEntry
{
	int32 itemId;
	int32 weight;  // relative probability weight (higher = more common)
	int32 minQty;
	int32 maxQty;
};

// ============================================================
//  ItemManager  (singleton)
//
//  Stores item templates and per-monster-type drop tables.
//  Call LoadItems() once at startup.
// ============================================================
class ItemManager
{
public:
	static ItemManager& Instance();

	// Populate hardcoded item templates and drop tables
	void LoadItems();

	// Returns nullptr if itemId not found
	const ItemTemplate* GetTemplate(int32 itemId) const;

	// Roll a random item drop for the given monsterType (0=Normal,1=Elite,2=Boss).
	// Returns an empty vector when nothing drops.
	vector<ItemInstance> RollDrops(int32 monsterType);

private:
	ItemManager() = default;

	unordered_map<int32, ItemTemplate>             _templates;
	unordered_map<int32, vector<MonsterDropEntry>> _dropTables; // monsterType -> entries
	mt19937                                        _rng;
	static atomic<uint64>                          _nextInstanceId;
};
