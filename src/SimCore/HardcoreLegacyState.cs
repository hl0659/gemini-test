using System.Text.Json;

namespace AshenSpire.SimCore;

public sealed record FallenClimberCorpse(
    Guid CorpseId,
    string ClimberName,
    int FloorNumber,
    float X,
    float Y,
    float Z,
    IReadOnlyList<string> DroppedItemIds,
    bool LootedByScavenger);

/// <summary>
/// Persistent Tower world state that survives Hardcore Legacy permadeath.
/// </summary>
public sealed class HardcoreLegacyState
{
    public uint WorldSeed { get; set; } = 0x5A1C_7012u;
    public int HighestUnlockedFloor { get; set; } = 1;
    public int TotalClimberDeaths { get; set; }
    public List<FallenClimberCorpse> FallenCorpses { get; set; } = [];
    public Dictionary<int, float> FloorSupplyIndex { get; set; } = new() { [1] = 1.0f, [2] = 0.55f };

    public void RecordClimberDeath(string climberName, int floorNumber, float x, float y, float z, IEnumerable<string> gearIds)
    {
        TotalClimberDeaths++;
        FallenCorpses.Add(new FallenClimberCorpse(
            CorpseId: Guid.NewGuid(),
            ClimberName: climberName,
            FloorNumber: floorNumber,
            X: x,
            Y: y,
            Z: z,
            DroppedItemIds: gearIds.ToList(),
            LootedByScavenger: false));
    }

    public string ToJson() => JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true });

    public static HardcoreLegacyState FromJson(string json) =>
        JsonSerializer.Deserialize<HardcoreLegacyState>(json)
        ?? throw new InvalidDataException("Invalid legacy tower save JSON.");
}
