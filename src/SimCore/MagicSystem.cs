namespace AshenSpire.SimCore;

public enum SpellDelivery
{
    Self,
    Touch,
    Projectile,
    AoENova
}

public enum SpellEffectKind
{
    // Rule-breaking Daggerfall-style utility magic
    Levitate,
    FortifyJump,
    FortifySpeed,
    WaterWalk,
    OpenLock,
    Telekinesis,
    Invisibility,
    MarkAnchor,
    RecallAnchor,
    Light,
    Paralyze,

    // Combat & Shadow Monarch magic
    ShadowStrike,
    BloodDrain,
    BoneLance,
    BladeInfusion
}

public sealed record CustomSpell(
    string Name,
    SpellDelivery Delivery,
    SpellEffectKind Effect,
    float Magnitude,
    float DurationSeconds)
{
    public float ComputeManaCost(int sorcerySkillLevel)
    {
        float deliveryMul = Delivery switch
        {
            SpellDelivery.Self => 0.85f,
            SpellDelivery.Touch => 1.0f,
            SpellDelivery.Projectile => 1.25f,
            SpellDelivery.AoENova => 1.9f,
            _ => 1.0f
        };

        float baseCost = Effect switch
        {
            SpellEffectKind.Light => 4f,
            SpellEffectKind.FortifyJump => 10f,
            SpellEffectKind.FortifySpeed => 10f,
            SpellEffectKind.WaterWalk => 12f,
            SpellEffectKind.OpenLock => 16f,
            SpellEffectKind.Levitate => 18f,
            SpellEffectKind.Telekinesis => 14f,
            SpellEffectKind.Invisibility => 24f,
            SpellEffectKind.MarkAnchor => 25f,
            SpellEffectKind.RecallAnchor => 30f,
            SpellEffectKind.Paralyze => 22f,
            SpellEffectKind.ShadowStrike => 15f,
            SpellEffectKind.BloodDrain => 18f,
            SpellEffectKind.BoneLance => 20f,
            SpellEffectKind.BladeInfusion => 16f,
            _ => 15f
        };

        float raw = baseCost * deliveryMul * (0.6f + Magnitude * 0.4f) * (1f + DurationSeconds * 0.04f);
        float skillDiscount = Math.Clamp(1.0f - sorcerySkillLevel * 0.005f, 0.45f, 1.0f);
        return MathF.Round(raw * skillDiscount, 1);
    }
}

public sealed record ShadowThrall(
    Guid Id,
    string ArchetypeId,
    string DisplayName,
    int PowerTier,
    float MaxHp,
    float CurrentHp,
    float AttackDamage,
    bool IsDeployed);

/// <summary>
/// Manages Jin-Woo style Shadow Extraction, Shadow Concealment (hide inside player's shadow),
/// Shadow Eruption, Shadow Exchange swaps, and Heresy Suspicion around mortal NPCs.
/// </summary>
public sealed class ShadowLegion
{
    private readonly List<ShadowThrall> _thralls = [];

    public bool AreShadowsConcealed { get; private set; } = true;
    public float HeresySuspicion { get; private set; }

    public IReadOnlyList<ShadowThrall> Thralls => _thralls;
    public IEnumerable<ShadowThrall> DeployedThralls => AreShadowsConcealed ? [] : _thralls.Where(t => t.IsDeployed);

    public int MaxCapacity(int soulCapacitySkill) => 2 + (soulCapacitySkill / 10);

    public bool TryExtract(string archetypeId, string displayName, int powerTier, int soulCapacitySkill, out ShadowThrall? extracted)
    {
        extracted = null;
        if (_thralls.Count >= MaxCapacity(soulCapacitySkill)) return false;

        float hp = 45f + powerTier * 35f;
        float dmg = 10f + powerTier * 6f;
        extracted = new ShadowThrall(
            Id: Guid.NewGuid(),
            ArchetypeId: archetypeId,
            DisplayName: $"Shadow {displayName}",
            PowerTier: powerTier,
            MaxHp: hp,
            CurrentHp: hp,
            AttackDamage: dmg,
            IsDeployed: !AreShadowsConcealed);

        _thralls.Add(extracted);
        return true;
    }

    /// <summary>Recalls all Shadow Thralls into the player's own shadow (0 town suspicion).</summary>
    public void ConcealIntoShadow()
    {
        AreShadowsConcealed = true;
        for (int i = 0; i < _thralls.Count; i++)
            _thralls[i] = _thralls[i] with { IsDeployed = false };
    }

    /// <summary>Erupts all stored Shadow Thralls onto the battlefield.</summary>
    public int EruptFromShadow()
    {
        AreShadowsConcealed = false;
        for (int i = 0; i < _thralls.Count; i++)
            _thralls[i] = _thralls[i] with { IsDeployed = true };
        return _thralls.Count;
    }

    public bool ToggleConcealment()
    {
        if (AreShadowsConcealed) EruptFromShadow();
        else ConcealIntoShadow();
        return AreShadowsConcealed;
    }

    public bool CanShadowExchange(Guid thrallId) =>
        !AreShadowsConcealed && _thralls.Any(t => t.Id == thrallId && t.IsDeployed && t.CurrentHp > 0f);

    /// <summary>Records town/witness suspicion if magic or un-concealed thralls are spotted by mortals.</summary>
    public void WitnessMagicUse(int witnessCount, bool thrallsVisible)
    {
        if (witnessCount <= 0) return;
        float gain = witnessCount * (thrallsVisible ? 18f : 10f);
        HeresySuspicion = Math.Clamp(HeresySuspicion + gain, 0f, 100f);
    }

    public void DecaySuspicion(float amount) =>
        HeresySuspicion = Math.Clamp(HeresySuspicion - Math.Max(0f, amount), 0f, 100f);
}
