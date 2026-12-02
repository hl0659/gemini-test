namespace AshenSpire.SimCore;

public enum FloorBiome
{
    WeepingFen,
    OssuaryQuarry,
    AshwoodWeald,
    DrownedCatacombs,
    IronCitadel
}

public sealed record FloorProfile(
    int FloorNumber,
    uint Seed,
    string Name,
    FloorBiome Biome,
    int RadiusMeters,
    int TownCount,
    int LabyrinthTiers,
    float DangerMultiplier,
    bool EnemyMagicPresent);

/// <summary>
/// Deterministic 100-floor tower generator seed &amp; profile table.
/// Floors 1 and 2 have authored vertical-slice profiles; floors 3..100 scale procedurally.
/// </summary>
public static class TowerFloorCatalog
{
    public static FloorProfile GetFloor(int floorNumber, uint worldSeed = 0x5A1C_7012u)
    {
        if (floorNumber < 1 || floorNumber > 100)
            throw new ArgumentOutOfRangeException(nameof(floorNumber), "Tower floors range from 1 to 100.");

        uint floorSeed = MixSeed(worldSeed, (uint)floorNumber);

        return floorNumber switch
        {
            1 => new FloorProfile(
                FloorNumber: 1,
                Seed: floorSeed,
                Name: "The Sunken Bastion & Weeping Fen",
                Biome: FloorBiome.WeepingFen,
                RadiusMeters: 640,
                TownCount: 1,
                LabyrinthTiers: 3,
                DangerMultiplier: 1.0f,
                EnemyMagicPresent: false),
            2 => new FloorProfile(
                FloorNumber: 2,
                Seed: floorSeed,
                Name: "The Ossuary Quarries",
                Biome: FloorBiome.OssuaryQuarry,
                RadiusMeters: 580,
                TownCount: 1,
                LabyrinthTiers: 4,
                DangerMultiplier: 1.65f,
                EnemyMagicPresent: true),
            _ => GenerateProceduralFloor(floorNumber, floorSeed)
        };
    }

    private static FloorProfile GenerateProceduralFloor(int floorNumber, uint floorSeed)
    {
        var biomes = Enum.GetValues<FloorBiome>();
        var biome = biomes[(int)(floorSeed % (uint)biomes.Length)];
        int radius = Math.Max(260, 650 - floorNumber * 3);
        int tiers = 3 + (floorNumber / 10);
        float danger = 1.0f + (floorNumber - 1) * 0.45f;

        return new FloorProfile(
            FloorNumber: floorNumber,
            Seed: floorSeed,
            Name: $"Floor {floorNumber} — {biome}",
            Biome: biome,
            RadiusMeters: radius,
            TownCount: floorNumber % 5 == 0 ? 2 : 1,
            LabyrinthTiers: tiers,
            DangerMultiplier: danger,
            EnemyMagicPresent: floorNumber >= 2);
    }

    public static uint MixSeed(uint a, uint b)
    {
        uint x = a ^ (b * 0x9E37_79B9u);
        x ^= x >> 16;
        x *= 0x85EB_CA6Bu;
        x ^= x >> 13;
        x *= 0xC2B2_AE35u;
        x ^= x >> 16;
        return x;
    }
}
