#pragma once

enum class SkillType : int32
{
	SingleDamage = 0,  // deals bonus damage to one target
	SelfHeal     = 1,  // restores caster HP
	AoeDamage    = 2,  // damages all monsters within range
};

struct SkillTemplate
{
	int32     skillId;
	string    name;
	SkillType type;
	int32     mpCost;
	float     cooldown;    // seconds
	int32     power;       // damage dealt (SingleDamage/AoeDamage) or HP healed (SelfHeal)
	float     range;       // max distance for SingleDamage / radius for AoeDamage
};
