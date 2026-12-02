namespace AshenSpire.SimCore;

public enum SkillCategory
{
    Martial,
    Physical,
    CraftAndMedicine,
    SocialAndCommand,
    ForbiddenArcana
}

public sealed record SkillDefinition(string Id, string DisplayName, SkillCategory Category, bool RequiresAwakening = false);

public sealed class SkillEntry
{
    public SkillDefinition Definition { get; }
    public int Level { get; private set; } = 1;
    public float Xp { get; private set; }

    public SkillEntry(SkillDefinition definition, int initialLevel = 1)
    {
        Definition = definition;
        Level = Math.Clamp(initialLevel, 1, 100);
    }

    public float XpForNextLevel => 50f * Level * (1f + Level * 0.15f);

    /// <summary>Adds learn-by-use XP and returns number of level-ups gained.</summary>
    public int GrantXp(float amount)
    {
        if (amount <= 0f || Level >= 100) return 0;
        Xp += amount;
        int gained = 0;
        while (Level < 100 && Xp >= XpForNextLevel)
        {
            Xp -= XpForNextLevel;
            Level++;
            gained++;
        }
        return gained;
    }
}

/// <summary>
/// Data-driven learn-by-use skill web (~36 v1 skills, structured to scale to 80+).
/// </summary>
public sealed class SkillBook
{
    public static readonly IReadOnlyList<SkillDefinition> Catalog =
    [
        // Martial
        new("one_handed_blades", "One-Handed Blades", SkillCategory.Martial),
        new("two_handed", "Two-Handed Weapons", SkillCategory.Martial),
        new("polearms", "Polearms", SkillCategory.Martial),
        new("shields", "Shieldcraft", SkillCategory.Martial),
        new("parrying", "Parrying", SkillCategory.Martial),
        new("archery", "Archery", SkillCategory.Martial),
        new("unarmed", "Unarmed Combat", SkillCategory.Martial),
        new("execution", "Execution & Anatomy", SkillCategory.Martial),

        // Physical & Subterfuge
        new("athletics", "Athletics", SkillCategory.Physical),
        new("climbing", "Climbing", SkillCategory.Physical),
        new("stealth", "Stealth", SkillCategory.Physical),
        new("lockpicking", "Lockpicking", SkillCategory.Physical),
        new("trap_disarm", "Trap Disarming", SkillCategory.Physical),
        new("cartography", "Cartography", SkillCategory.Physical),
        new("endurance", "Endurance", SkillCategory.Physical),

        // Craft & Medicine
        new("mining", "Mining", SkillCategory.CraftAndMedicine),
        new("woodcutting", "Woodcutting", SkillCategory.CraftAndMedicine),
        new("butchery", "Skinning & Butchery", SkillCategory.CraftAndMedicine),
        new("smithing", "Smithing & Tempering", SkillCategory.CraftAndMedicine),
        new("alchemy", "Alchemy", SkillCategory.CraftAndMedicine),
        new("first_aid", "First Aid & Surgery", SkillCategory.CraftAndMedicine),
        new("appraisal", "Appraisal", SkillCategory.CraftAndMedicine),

        // Social & Command
        new("mercantile", "Mercantile", SkillCategory.SocialAndCommand),
        new("persuasion", "Persuasion", SkillCategory.SocialAndCommand),
        new("intimidation", "Intimidation", SkillCategory.SocialAndCommand),
        new("leadership", "Leadership", SkillCategory.SocialAndCommand),
        new("lore", "Tower Lore", SkillCategory.SocialAndCommand),

        // Forbidden Arcana (Unlocked upon Awakening)
        new("shadow_mastery", "Shadow Mastery", SkillCategory.ForbiddenArcana, RequiresAwakening: true),
        new("soul_capacity", "Soul Capacity", SkillCategory.ForbiddenArcana, RequiresAwakening: true),
        new("ruin_sorcery", "Ruin & Utility Sorcery", SkillCategory.ForbiddenArcana, RequiresAwakening: true),
        new("bloodcraft", "Bloodcraft", SkillCategory.ForbiddenArcana, RequiresAwakening: true),
    ];

    private readonly Dictionary<string, SkillEntry> _entries = new(StringComparer.Ordinal);

    public bool IsAwakened { get; private set; }

    public SkillBook(bool awakened = false)
    {
        IsAwakened = awakened;
        foreach (var def in Catalog)
            _entries[def.Id] = new SkillEntry(def);
    }

    public void Awaken() => IsAwakened = true;

    public int GetLevel(string skillId) =>
        _entries.TryGetValue(skillId, out var entry) ? entry.Level : 1;

    public int Practice(string skillId, float xp)
    {
        if (!_entries.TryGetValue(skillId, out var entry)) return 0;
        if (entry.Definition.RequiresAwakening && !IsAwakened) return 0;
        return entry.GrantXp(xp);
    }

    public IEnumerable<SkillEntry> AllVisibleSkills() =>
        _entries.Values.Where(e => !e.Definition.RequiresAwakening || IsAwakened);
}
