namespace AshenSpire.SimCore;

public enum StrikeDirection
{
    LeftSlash,
    RightSlash,
    OverheadChop,
    Thrust
}

public enum HitZone
{
    Torso,
    Head,
    Arm,
    Leg
}

public readonly record struct CombatHitInput(
    float BaseWeaponDamage,
    int WeaponSkillLevel,
    StrikeDirection Direction,
    HitZone Zone,
    bool TargetBlocking,
    bool TargetInParryWindow,
    float TargetArmorMitigation,
    float BleedChanceBase);

public readonly record struct CombatHitResult(
    float HealthDamage,
    float PostureDamage,
    bool WasParried,
    bool TriggeredStagger,
    bool InflictedBleed,
    bool InflictedLimbTrauma);

public static class CombatMath
{
    public static CombatHitResult ResolveStrike(CombatHitInput input, Random rng)
    {
        if (input.TargetInParryWindow)
        {
            return new CombatHitResult(
                HealthDamage: 0f,
                PostureDamage: 35f,
                WasParried: true,
                TriggeredStagger: true,
                InflictedBleed: false,
                InflictedLimbTrauma: false);
        }

        float skillScalar = 1f + input.WeaponSkillLevel * 0.012f;
        float directionScalar = input.Direction switch
        {
            StrikeDirection.OverheadChop => 1.2f,
            StrikeDirection.Thrust => 1.1f,
            _ => 1.0f
        };
        float zoneScalar = input.Zone switch
        {
            HitZone.Head => 1.45f,
            HitZone.Torso => 1.0f,
            HitZone.Arm => 0.85f,
            HitZone.Leg => 0.85f,
            _ => 1.0f
        };

        float raw = input.BaseWeaponDamage * skillScalar * directionScalar * zoneScalar;
        if (input.TargetBlocking)
        {
            float chip = raw * 0.18f;
            float posture = raw * 0.9f;
            return new CombatHitResult(
                HealthDamage: MathF.Round(chip, 1),
                PostureDamage: MathF.Round(posture, 1),
                WasParried: false,
                TriggeredStagger: false,
                InflictedBleed: false,
                InflictedLimbTrauma: false);
        }

        float armorFactor = Math.Clamp(1f - input.TargetArmorMitigation, 0.15f, 1f);
        float finalDmg = MathF.Round(raw * armorFactor, 1);
        float bleedChance = Math.Clamp(input.BleedChanceBase * (1f - input.TargetArmorMitigation * 0.6f), 0f, 0.95f);
        bool bleed = rng.NextSingle() < bleedChance;
        bool limbTrauma = (input.Zone == HitZone.Arm || input.Zone == HitZone.Leg) && finalDmg >= 14f;

        return new CombatHitResult(
            HealthDamage: finalDmg,
            PostureDamage: MathF.Round(raw * 0.55f, 1),
            WasParried: false,
            TriggeredStagger: finalDmg >= 22f,
            InflictedBleed: bleed,
            InflictedLimbTrauma: limbTrauma);
    }
}
