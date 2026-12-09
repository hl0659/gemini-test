// Copyright Ashen Spire. All Rights Reserved.

#include "AshenGameplayTags.h"

namespace AshenGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Attacking,   "Combat.State.Attacking");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Windup,      "Combat.State.Windup");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Active,      "Combat.State.Active");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Recovery,    "Combat.State.Recovery");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Blocking,    "Combat.State.Blocking");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_ParryWindow, "Combat.State.ParryWindow");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Feinted,     "Combat.State.Feinted");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Dodging,     "Combat.State.Dodging");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Staggered,        "Combat.State.Staggered");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Chilled,          "Combat.State.Chilled");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_BattleSurge,      "Combat.State.BattleSurge");
	UE_DEFINE_GAMEPLAY_TAG(Combat_State_Dead,             "Combat.State.Dead");

	UE_DEFINE_GAMEPLAY_TAG(Skill_State_Casting,           "Skill.State.Casting");
	UE_DEFINE_GAMEPLAY_TAG(Skill_State_Charging,          "Skill.State.Charging");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Buff_FrostAura,          "Skill.Buff.FrostAura");

	UE_DEFINE_GAMEPLAY_TAG(Skill_Warrior_Kick,            "Skill.Warrior.Kick");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Warrior_BattleSurge,     "Skill.Warrior.BattleSurge");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Knight_OverheadStrike,   "Skill.Knight.OverheadStrike");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Elementalist_Fireball,   "Skill.Elementalist.Fireball");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Elementalist_FireBolt,   "Skill.Elementalist.FireBolt");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Combo_FrostAura,         "Skill.Combo.FrostAura");
	UE_DEFINE_GAMEPLAY_TAG(Skill_Goblin_ShamanRally,      "Skill.Goblin.ShamanRally");

	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Skill_Main1,          "Cooldown.Skill.Main1");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Skill_Main2,          "Cooldown.Skill.Main2");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Skill_Subclass,       "Cooldown.Skill.Subclass");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Skill_Combo,          "Cooldown.Skill.Combo");

	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_SlashLeft,  "Combat.Attack.SlashLeft");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_SlashRight, "Combat.Attack.SlashRight");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_Thrust,     "Combat.Attack.Thrust");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_Overhead,   "Combat.Attack.Overhead");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_Kick,       "Combat.Attack.Kick");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_Push,       "Combat.Attack.Push");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_PushAttack, "Combat.Attack.PushAttack");
	UE_DEFINE_GAMEPLAY_TAG(Combat_Attack_DashAttack, "Combat.Attack.DashAttack");

	UE_DEFINE_GAMEPLAY_TAG(Sense_Sight_Darkvision,   "Sense.Sight.Darkvision");
	UE_DEFINE_GAMEPLAY_TAG(Sense_Sight_Zoom,         "Sense.Sight.Zoom");
	UE_DEFINE_GAMEPLAY_TAG(Sense_Hearing_Radar,      "Sense.Hearing.Radar");
	UE_DEFINE_GAMEPLAY_TAG(Sense_Perception_Danger,  "Sense.Perception.Danger");

	UE_DEFINE_GAMEPLAY_TAG(AI_Role_Frontliner,       "AI.Role.Frontliner");
	UE_DEFINE_GAMEPLAY_TAG(AI_Role_Skirmisher,       "AI.Role.Skirmisher");
	UE_DEFINE_GAMEPLAY_TAG(AI_Role_Ranged,           "AI.Role.Ranged");
	UE_DEFINE_GAMEPLAY_TAG(AI_Role_Support,          "AI.Role.Support");
}
