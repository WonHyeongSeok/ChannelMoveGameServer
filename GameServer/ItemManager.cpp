#include "pch.h"
#include "ItemManager.h"

atomic<uint64> ItemManager::_nextInstanceId{ 1 };

ItemManager& ItemManager::Instance()
{
	static ItemManager instance;
	return instance;
}

// ============================================================
//  LoadItems
//  Item IDs:
//   1  Short Sword      (Weapon)
//   2  Iron Shield      (Armor)
//   3  Health Potion    (Consumable, +50 HP)
//   4  Large Health Pot (Consumable, +150 HP)
//   5  Goblin Ear       (Material)
//   6  Orc Tusk         (Material)
//   7  Dragon Scale     (Material)
//   8  Elven Blade      (Weapon, elite drop)
//   9  Dragon Armor     (Armor, boss drop)
// ============================================================
void ItemManager::LoadItems()
{
	_rng.seed(static_cast<uint32>(std::chrono::steady_clock::now().time_since_epoch().count()));

	auto add = [&](ItemTemplate t) { _templates[t.itemId] = t; };

	// Weapons
	add({ 1, "Short Sword",  ItemType::Weapon,     8,  0,   0, 50 });
	add({ 8, "Elven Blade",  ItemType::Weapon,    20,  0,   0,  5 });

	// Armors
	add({ 2, "Iron Shield",  ItemType::Armor,      0,  5,   0, 40 });
	add({ 9, "Dragon Armor", ItemType::Armor,      0, 25,   0,  2 });

	// Consumables
	add({ 3, "Health Potion",       ItemType::Consumable, 0, 0,  50, 80 });
	add({ 4, "Large Health Potion", ItemType::Consumable, 0, 0, 150, 30 });

	// Materials
	add({ 5, "Goblin Ear",    ItemType::Material, 0, 0, 0, 100 });
	add({ 6, "Orc Tusk",      ItemType::Material, 0, 0, 0,  80 });
	add({ 7, "Dragon Scale",  ItemType::Material, 0, 0, 0,  10 });

	// --- Drop tables (monsterType 0=Normal, 1=Elite, 2=Boss) ---
	_dropTables[0] = {  // Normal monsters (Goblin)
		{ 3, 60, 1, 2 },  // Health Potion  (common)
		{ 5, 80, 1, 1 },  // Goblin Ear     (very common)
		{ 1, 20, 1, 1 },  // Short Sword    (uncommon)
	};
	_dropTables[1] = {  // Elite monsters (Orc Champion)
		{ 3, 50, 1, 3 },  // Health Potion
		{ 4, 30, 1, 1 },  // Large Health Potion
		{ 6, 70, 1, 2 },  // Orc Tusk
		{ 8, 10, 1, 1 },  // Elven Blade    (rare)
		{ 2, 25, 1, 1 },  // Iron Shield
	};
	_dropTables[2] = {  // Boss monsters (Dragon)
		{ 4, 80, 2, 5 },  // Large Health Potion (guaranteed-ish)
		{ 7, 60, 1, 3 },  // Dragon Scale
		{ 9, 20, 1, 1 },  // Dragon Armor   (rare)
		{ 8, 30, 1, 1 },  // Elven Blade
	};

	std::cout << "[ItemManager] Loaded " << _templates.size() << " item templates, "
		<< _dropTables.size() << " drop tables" << std::endl;
}

const ItemTemplate* ItemManager::GetTemplate(int32 itemId) const
{
	auto it = _templates.find(itemId);
	return (it != _templates.end()) ? &it->second : nullptr;
}

// ============================================================
//  RollDrops
//  For each entry in the drop table, perform an independent
//  weight-based check.  This allows multiple items to drop.
// ============================================================
vector<ItemInstance> ItemManager::RollDrops(int32 monsterType)
{
	vector<ItemInstance> result;

	auto tableIt = _dropTables.find(monsterType);
	if (tableIt == _dropTables.end())
		return result;

	// Calculate total weight for probability normalisation
	int32 totalWeight = 0;
	for (const auto& e : tableIt->second)
		totalWeight += e.weight;
	if (totalWeight == 0)
		return result;

	// Each entry has an independent drop chance = weight / totalWeight
	// Roll 0-99 per entry; drop if roll < (weight * 100 / totalWeight)
	uniform_int_distribution<int32> dist(0, 99);
	for (const auto& e : tableIt->second)
	{
		int32 threshold = e.weight * 100 / totalWeight;
		if (dist(_rng) < threshold)
		{
			uniform_int_distribution<int32> qtyDist(e.minQty, e.maxQty);
			ItemInstance inst;
			inst.instanceId = _nextInstanceId.fetch_add(1);
			inst.itemId     = e.itemId;
			inst.quantity   = qtyDist(_rng);
			result.push_back(inst);
		}
	}

	return result;
}
