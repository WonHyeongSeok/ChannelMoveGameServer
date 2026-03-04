#include "pch.h"
#include "SkillManager.h"

SkillManager& SkillManager::Instance()
{
	static SkillManager instance;
	return instance;
}

void SkillManager::LoadSkills()
{
	auto add = [&](SkillTemplate t) { _skills[t.skillId] = t; };

	//            id  name            type                  mp  cd   power  range
	add({ 1, "Power Strike",  SkillType::SingleDamage, 15, 5.f,  200, 10.f });
	add({ 2, "Battle Heal",   SkillType::SelfHeal,     20, 8.f,   60,  0.f });
	add({ 3, "Whirlwind",     SkillType::AoeDamage,    30,12.f,  120, 15.f });
	add({ 4, "Rapid Strike",  SkillType::SingleDamage, 10, 2.f,  150,  8.f });

	std::cout << "[SkillManager] Loaded " << _skills.size() << " skills" << std::endl;
}

const SkillTemplate* SkillManager::GetSkill(int32 skillId) const
{
	auto it = _skills.find(skillId);
	return (it != _skills.end()) ? &it->second : nullptr;
}
