# Co-op Networking Contract (Milestone A → B)

> Audit of what is server-authoritative, replicated, cosmetic-per-client or still single-player, against the code on
> branch `coop/net-contract-and-smoke`. Rule 11 (`AGENTS.md`): server decides hits/damage/AI/abilities; gore/VFX are
> cosmetic per client; anything players see randomised comes from a replicated seed. Status words follow `AGENTS.md`.
> **Classes:** `Verified` = Implemented & Verified (a check that can fail ran) · `Fixed` = Fixed in This Branch ·
> `Deferred` = Deferred to Milestone B (reason given).

## 1. Player melee combat (`AAshenCharacter`, `UAshenCombatComponent`)
| Item | Evidence | Class |
|---|---|---|
| `UAshenCombatComponent` + `ReplicatedAttackState` replicate; `bReplicates`/`SetReplicateMovement(true)` explicit on player + enemy | `AshenCombatComponent.cpp` ctor + `GetLifetimeReplicatedProps`; `AshenCharacter.cpp`/`AshenEnemyCharacter.cpp` ctors | Fixed (flags were inherited only) |
| Input RPCs: `ServerRequestAttackPressed/Released`, `ServerStartBlock/StopBlock`, `ServerRequestPushOrBash`, `ServerRequestDodgeStep` (Server, Reliable) | `AshenCombatComponent.h`; public `Request*`/`StartBlock`/`StopBlock` run directly with authority (Standalone/ListenServer host, zero latency) and only forward on an autonomous client (`ShouldForwardInputToServer`) | Fixed |
| Server sanitizes client dodge direction (non-finite → rejected, Z flattened, re-normalized, zero → backstep) | `SanitizeDodgeDirection`; server still re-checks cooldown, stamina, grounded | Fixed |
| Hit detection/damage/posture/stagger/knockdown/Battle Surge are authority-only: `PerformActiveBladeSweep`, `ReceiveMeleeHit` (inert + warning on clients), `BeginAttack`/`BeginComboNode`, Feint, Active-phase lunge | `AshenCombatComponent.cpp` | Fixed |
| `ReplicatedAttackState` now reaches the owner too (was `COND_SimulatedOnly`): with no local prediction it is the only thing driving the owner's swing/block/stagger presentation | `GetLifetimeReplicatedProps` | Fixed |
| Battle Surge meter/time server-owned and replicated (`AshenCombat.Skills.BattleSurge`) | `AshenCombatComponent.h` `UPROPERTY(Replicated)` | Verified |
| Dodge/lunge use server-side `LaunchCharacter` → autonomous client sees a CMC correction at ~RTT | `RequestDodgeStep` | Deferred: needs a predicted dodge (CMC saved move) |
| Owner's own swing animates one RTT late (no prediction); `OnRep_ReplicatedAttackState` does not restore `CurrentComboNodeIndex`, so clients/proxies use legacy attack-profile timing and no per-node camera feel | `OnRep_ReplicatedAttackState`, `HandleCombatPhaseChanged` | Deferred: needs prediction + node resolution by `ComboNodeId` (Hayden feel call) |

## 2. GAS skills & attributes (`UAshenSkillComponent`, `UAshenAttributeSet`, `UAbilitySystemComponent`)
| Item | Evidence | Class |
|---|---|---|
| `UAshenAttributeSet` has no `GetLifetimeReplicatedProps`/`OnRep_*`: health, stamina, posture, mana exist only on the server (clients see defaults; client-side regen in `TickRegeneration` runs on unreplicated values) | `AshenAttributeSet.cpp` (no replication), `AshenCombatComponent.cpp:TickRegeneration` | Deferred: ~20 attributes need rep-notify + HUD path; larger than this task |
| Ability grants/activation: `GrantSlotAbility` calls `ASC->GiveAbility` without an authority gate; client `TryActivateAbility` has no spec; only one ability (`AshenGameplayAbility.cpp:397`) is `ServerOnly` | `AshenSkillComponent.cpp:126,240,289` | Deferred: skills are host-only until grants are server-side and input routes through ASC |
| Battle Surge activation is server-only (`TryActivateBattleSurge` authority-gated) | `AshenCombatComponent.cpp` | Verified (existing logic test) |

## 3. Enemy AI, Director, Gore & Loot
| Item | Evidence | Class |
|---|---|---|
| Director refuses to run on `NM_Client` (`bDisabledOnClient`, logs error) | `AshenCombatDirectorSubsystem.cpp:52,67,1391` | Verified (`AshenCombat.Director.*`) |
| Gore apply/bleed server-only (`HasAuthority`); `SeveredZoneMask` + `LastSeverEvent` replicated, clients rebuild stumps/gibs from mask + seed (`bReplicates=false` gib actors) | `AshenGoreComponent.cpp:166,229,476`, `AshenGoreTypes.cpp:138` | Verified (`AshenCombat.Gore.*`) |
| `OnRep_SeveredZoneMask` dereferenced `GetOwner()` unguarded | `AshenGoreComponent.cpp:77` | Fixed |
| Loot: `UAshenLootComponent`, `UAshenInventoryComponent`, `AAshenDroppedWeaponPickup` replicate; loot RPCs on `AAshenCharacter` execute through server-gated `UAshenInteractionComponent` (`HasAuthority`, atomic `EntryId`) | `AshenLootTypes.cpp:86,200,392`, `AshenInteractionComponent.cpp:367-487` | Verified (`AshenCombat.AI.GoblinPackMoraleRoarStallAndLoot`) |
| Enemy hit reactions via `MulticastPlayHitReaction` and friends (NetMulticast, Unreliable) | `AshenEnemyCharacter.h:127,131,180` | Verified (`AshenCombat.EnemyAnim.*`) |
| `AAshenFireballProjectile` is not replicated (spawned on the server only) → remote clients see no fireball | `AshenFireballProjectile.cpp` (no `bReplicates`) | Deferred: cosmetic projectile replication / client-side mirror |

## 4. Cosmetic SFX & VFX
| Item | Evidence | Class |
|---|---|---|
| Impact cues (blood, sparks, impact SFX) go through `MulticastPlayCombatImpactFX` (NetMulticast, Unreliable, `FAshenImpactCueNet` ≤ 32 B: 1 cm location, 16-bit normals, seed, event enum, flags). Single playback path: runs once locally on Standalone/ListenServer host, once per remote client, skipped on `NM_DedicatedServer` | `AshenCombatComponent.cpp`, `AshenCombatAudioConfig.h` | Fixed (Checked: wire size + local-once, see §7) |
| Blood decals + variant picks derive from the cue seed (`RandomSeed`); decal ring buffer is per-client | `AshenCombatVFXSubsystem` | Verified (`AshenCombat.Foundations.AudioVFXDataAssetAndTrail`) |
| Swing whoosh/blade trail play on whichever machine advances the phase (owner, proxies, host); 1P trail only for the local viewer | `DispatchPendingSwingWhoosh`, `HandleCombatPhaseChanged` | Deferred: unverified, needs a 2-client PIE audio/trail capture |
| World-wall "steel clang" sparks/SFX (`PerformActiveBladeSweep` solid-wall branch) are server-local, not multicast; `AshenDungeonGameMode.cpp:396,403` ambient `PlaySoundAtLocation` also local | `AshenCombatComponent.cpp` | Deferred: minor, route through a second cue type |

## 5. 1P split-rig / Mutable / external views
| Item | Evidence | Class |
|---|---|---|
| 1P arms/weapon/body meshes are owner-only and gated on `IsLocalFirstPersonViewer()`; presentation only, nothing authoritative | `AshenFirstPersonRigComponent.cpp`, `AshenCharacter.cpp` | Verified (render suite `AshenPIE.MutableArms1PVerification`, single-player) |
| `UAshenEquipmentComponent` loadout has no replicated state: each client builds Mutable from its own local loadout, so teammates look like default John | `AshenEquipmentComponent.h` (no `Replicated`) | Deferred: replicate a compact loadout id/struct, rebuild Mutable on `OnRep` |
| Third-person external views (camp/cutscene) are not exercised with 2 players | n/a | Deferred |

## 6. Dungeon, shrines, death rollback, Test Room
| Item | Evidence | Class |
|---|---|---|
| `AAshenDungeonGameMode` is server-only by nature but assumes one player: `GetPlayerPawn(World, 0)`; shrine/death-rollback/Fragmented Soul flows are Player 0 only | `AshenDungeonGameMode.cpp:99` | Deferred: per-player rollback state + shrine ownership |
| Layout generation is seed-driven (`StartExpeditionWithSeed`); how room actors reach clients (replicated vs deterministic regen) is unverified | `AshenDungeonGameMode.h:41` | Deferred: needs a 2-client dungeon soak |
| Test Room HUD prompt reads `GetAuthGameMode<AAshenTestRoomGameMode>()` (host-only) | `AshenHUD.cpp:497` | Deferred (already in ROADMAP polish list) |

## 7. What the checks prove (and don't)
- `AshenCombat.Net.CoopAuthorityAndReplicationContract` (logic, `-NullRHI`, Standalone world, no NetDriver): replication
  flags + every `CPF_Net` property registered for the 7 classes; RPC `UFunction` flags; cue wire size/round-trip; dodge
  sanitizer; RPC thunks start exactly one swing/block/push/dodge; multicast plays audio once (== one direct call);
  a `ROLE_SimulatedProxy` swing reaches Active but deals 0 damage while the same swing under authority deals >10;
  non-authority input and `ReceiveMeleeHit` are inert.
- **Not proven by it:** real client→server delivery, bandwidth, dedicated-server skip (`NM_DedicatedServer` branch is
  code-reviewed only; a logic world cannot be a dedicated server), VFX playback (VFX telemetry records nothing under `-NullRHI`).

## 8. 2-player ListenServer + Client PIE
`AshenPIE.CoopListenServerClientSmoke` (`Source/AshenEditor/Private/AshenCoopPIETests.cpp`, in `-Render`): one in-process
PIE session on `L_CombatTestRoom` (`PIE_ListenServer`, 2 players = host + 1 `NM_Client`). It asserts both worlds spin
up, the client pawn is `ROLE_AutonomousProxy` and its server copy `ROLE_Authority`, a client `RequestAttackPressed`
starts exactly one server swing (and none locally), `ReplicatedAttackState` reaches the owning client, and client
`StartBlock`/`StopBlock` flip the server's block. It fails closed if any stage is skipped. **It worked in UE 5.9, no
engine limitation hit.** Honest history: runs 1-2 failed on my own harness bugs (stale client-world pointer after
travel, then a crash from it); run 3 passed. Not covered: dodge/push over the wire, host→client proxy view, damage.
Found by running it (all in §2/§4 above): `GiveAbility` was called on clients (guarded now), Director logged an
`Error` on every client (now `Log`), and `AshenSkillDataAsset` loadout subobjects are not net-addressable, so the
ASC warns `SupportsObject ... NOT Supported`. That warning is allow-listed in `tools/CheckVerify.ps1`
(`[RULE-5 REVIEW]`, scoped to that asset class) until skill replication is done in Milestone B.
