#pragma once
#include "SkillData.h"

// ============================================================
//  SkillManager  (singleton)
//
//  Stores all skill templates.
//  Call LoadSkills() once at startup.
//
//  Skill IDs:
//   1  Power Strike   (SingleDamage, 2x ATK)
//   2  Battle Heal    (SelfHeal,     restore 60 HP)
//   3  Whirlwind      (AoeDamage,    hit everything in radius 15)
//   4  Rapid Strike   (SingleDamage, fast 1.5x ATK, low cooldown)
// ============================================================
class SkillManager
{
public:
	static SkillManager& Instance();

	void LoadSkills();

	// Returns nullptr if skillId is not registered
	const SkillTemplate* GetSkill(int32 skillId) const;

private:
	SkillManager() = default;

	unordered_map<int32, SkillTemplate> _skills;
};
