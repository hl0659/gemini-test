using AshenSpire.SimCore;

int passed = 0;

void Assert(bool condition, string name)
{
    if (!condition)
        throw new Exception($"TEST FAILED: {name}");
    passed++;
    Console.WriteLine($"[PASS] {name}");
}

// 1. 100-Floor Deterministic Catalog
var f1 = TowerFloorCatalog.GetFloor(1);
var f2 = TowerFloorCatalog.GetFloor(2);
var f100 = TowerFloorCatalog.GetFloor(100);
Assert(f1.Biome == FloorBiome.WeepingFen && !f1.EnemyMagicPresent, "Floor 1 profile matches mortal frontier slice");
Assert(f2.Biome == FloorBiome.OssuaryQuarry && f2.EnemyMagicPresent, "Floor 2 profile introduces enemy magic");
Assert(f100.FloorNumber == 100 && f100.Seed == TowerFloorCatalog.GetFloor(100).Seed, "Floor 100 deterministic seed holds");

// 2. Learn-by-use Skill Progression & Awakening Gate
var skills = new SkillBook(awakened: false);
Assert(skills.Practice("shadow_mastery", 500f) == 0, "Forbidden arcana cannot level before Awakening");
int gained = skills.Practice("one_handed_blades", 200f);
Assert(gained >= 2 && skills.GetLevel("one_handed_blades") >= 3, "Martial skill levels through practice");
skills.Awaken();
Assert(skills.Practice("shadow_mastery", 200f) >= 2, "Awakening unlocks Forbidden Arcana practice");

// 3. Shadow Storage, Eruption, Exchange & Heresy Suspicion
var legion = new ShadowLegion();
Assert(legion.TryExtract("fen_stalker", "Fen Stalker", 2, skills.GetLevel("soul_capacity"), out var thrall), "Shadow extraction succeeds within capacity");
Assert(legion.AreShadowsConcealed && !legion.DeployedThralls.Any(), "New thralls default concealed inside player shadow");
legion.WitnessMagicUse(3, thrallsVisible: false);
float suspWithoutThralls = legion.HeresySuspicion;
legion.EruptFromShadow();
Assert(legion.DeployedThralls.Count() == 1 && legion.CanShadowExchange(thrall!.Id), "Erupted thrall is valid target for Shadow Exchange");
legion.WitnessMagicUse(2, thrallsVisible: true);
Assert(legion.HeresySuspicion > suspWithoutThralls, "Visible thralls spike town Heresy Suspicion");
legion.ConcealIntoShadow();
Assert(!legion.DeployedThralls.Any(), "Concealment hides all thralls back into player shadow");

// 4. Composable Daggerfall Utility Spell Costs
var levitate = new CustomSpell("Sky-Walk", SpellDelivery.Self, SpellEffectKind.Levitate, Magnitude: 1.5f, DurationSeconds: 20f);
var openLock = new CustomSpell("Shatter-Ward", SpellDelivery.Touch, SpellEffectKind.OpenLock, Magnitude: 2f, DurationSeconds: 0f);
Assert(levitate.ComputeManaCost(1) > levitate.ComputeManaCost(50), "Higher sorcery skill lowers mana cost");
Assert(openLock.ComputeManaCost(10) > 0f, "Utility spell calculates positive mana cost");

// 5. Combat Math (Parry vs Direct Hit)
var parryRes = CombatMath.ResolveStrike(new CombatHitInput(24f, 15, StrikeDirection.OverheadChop, HitZone.Head, false, true, 0.3f, 0.4f), new Random(42));
Assert(parryRes.WasParried && parryRes.HealthDamage == 0f && parryRes.TriggeredStagger, "Timed parry negates damage and staggers attacker");
var directRes = CombatMath.ResolveStrike(new CombatHitInput(30f, 20, StrikeDirection.OverheadChop, HitZone.Head, false, false, 0.2f, 0.5f), new Random(42));
Assert(directRes.HealthDamage > 30f, "Overhead head strike scales above base damage");

// 6. Hardcore Legacy Persistence
var legacy = new HardcoreLegacyState();
legacy.RecordClimberDeath("Kael", 1, 14.5f, 1.0f, -8.2f, ["iron_longsword", "leather_jerkin"]);
var roundTrip = HardcoreLegacyState.FromJson(legacy.ToJson());
Assert(roundTrip.TotalClimberDeaths == 1 && roundTrip.FallenCorpses[0].ClimberName == "Kael", "Hardcore Legacy JSON preserves fallen climber corpse");

Console.WriteLine($"\nAll {passed} SimCore tests passed.");
