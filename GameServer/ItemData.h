#pragma once

enum class ItemType : int32
{
	Weapon     = 0,
	Armor      = 1,
	Consumable = 2,
	Material   = 3,
};

// Read-only definition shared across all instances of the same item type
struct ItemTemplate
{
	int32    itemId;
	string   name;
	ItemType type;
	int32    attackBonus;   // weapon bonus
	int32    defenseBonus;  // armor bonus
	int32    hpRestore;     // HP healed when consumed
	int32    dropWeight;    // relative weight in monster drop table
};

// Per-player item slot (stackable by itemId)
struct ItemInstance
{
	uint64 instanceId; // unique slot identifier
	int32  itemId;
	int32  quantity;
};
