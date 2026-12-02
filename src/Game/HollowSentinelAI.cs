using Godot;
using AshenSpire.SimCore;

namespace AshenSpire.Game;

public enum SentinelState
{
    Idle,
    Pursue,
    Windup,
    Strike,
    Staggered,
    DefeatedAwaitingExtraction,
    ShadowThrallActive
}

/// <summary>
/// Articulated Hollow Sentinel Construct &amp; extractable Solo-Leveling Shadow Thrall.
/// Drives SentinelRoot child limbs (Torso, Head, LeftArm, RightArm, Legs) from SimCore CombatMath.
/// </summary>
public partial class HollowSentinelAI : CharacterBody3D
{
    public SentinelState State { get; private set; } = SentinelState.Pursue;
    public float MaxHp { get; } = 120f;
    public float CurrentHp { get; private set; } = 120f;
    public float Posture { get; private set; } = 100f;
    public bool IsShadowThrall => State == SentinelState.ShadowThrallActive;
    public Guid? BoundThrallId { get; private set; }

    private Node3D? _visualRoot;
    private Node3D? _torso;
    private Node3D? _head;
    private Node3D? _leftArm;
    private Node3D? _rightArm;
    private Node3D? _legs;

    private FirstPersonClimber _player = null!;
    private CombatVfxManager _vfx = null!;
    private float _stateTimer;
    private float _animTime;
    private bool _strikeDealt;
    private readonly Random _rng = new(707);

    public void Initialize(FirstPersonClimber player, CombatVfxManager vfx)
    {
        _player = player;
        _vfx = vfx;
    }

    public override void _Ready()
    {
        var col = new CollisionShape3D
        {
            Shape = new CapsuleShape3D { Radius = 0.48f, Height = 1.85f },
            Position = new Vector3(0f, 0.95f, 0f)
        };
        AddChild(col);

        const string sentinelPath = "res://assets/kits/hollow_sentinel.glb";
        if (ResourceLoader.Exists(sentinelPath))
        {
            var packed = GD.Load<PackedScene>(sentinelPath);
            if (packed?.Instantiate() is Node3D root)
            {
                _visualRoot = root;
                AddChild(root);
                _torso = root.FindChild("Torso", true, false) as Node3D;
                _head = root.FindChild("Head", true, false) as Node3D;
                _leftArm = root.FindChild("LeftArm", true, false) as Node3D;
                _rightArm = root.FindChild("RightArm", true, false) as Node3D;
                _legs = root.FindChild("Legs", true, false) as Node3D;
            }
        }
    }

    public override void _PhysicsProcess(double delta)
    {
        float dt = (float)delta;
        _animTime += dt;

        if (!IsOnFloor())
            Velocity += new Vector3(0f, -9.8f * dt, 0f);

        switch (State)
        {
            case SentinelState.Pursue:
                UpdatePursue(dt);
                break;
            case SentinelState.Windup:
                UpdateWindup(dt);
                break;
            case SentinelState.Strike:
                UpdateStrike(dt);
                break;
            case SentinelState.Staggered:
                _stateTimer -= dt;
                Velocity = new Vector3(0f, Velocity.Y, 0f);
                if (_stateTimer <= 0f)
                {
                    Posture = 100f;
                    State = SentinelState.Pursue;
                }
                break;
            case SentinelState.DefeatedAwaitingExtraction:
                Velocity = Vector3.Zero;
                break;
            case SentinelState.ShadowThrallActive:
                UpdateShadowThrall(dt);
                break;
        }

        MoveAndSlide();
        AnimateLimbs(dt);
    }

    private void UpdatePursue(float dt)
    {
        Vector3 toPlayer = _player.GlobalPosition - GlobalPosition;
        toPlayer.Y = 0f;
        float dist = toPlayer.Length();

        if (dist > 0.05f)
        {
            float targetYaw = Mathf.Atan2(toPlayer.X, toPlayer.Z);
            Rotation = new Vector3(0f, Mathf.LerpAngle(Rotation.Y, targetYaw, dt * 6.5f), 0f);
        }

        if (dist <= 2.35f)
        {
            Velocity = new Vector3(0f, Velocity.Y, 0f);
            State = SentinelState.Windup;
            _stateTimer = 0.72f;
            _strikeDealt = false;
        }
        else
        {
            Vector3 dir = toPlayer.Normalized();
            Velocity = new Vector3(dir.X * 2.5f, Velocity.Y, dir.Z * 2.5f);
        }
    }

    private void UpdateWindup(float dt)
    {
        _stateTimer -= dt;
        Vector3 toPlayer = _player.GlobalPosition - GlobalPosition;
        toPlayer.Y = 0f;
        if (toPlayer.Length() > 0.05f)
        {
            float targetYaw = Mathf.Atan2(toPlayer.X, toPlayer.Z);
            Rotation = new Vector3(0f, Mathf.LerpAngle(Rotation.Y, targetYaw, dt * 4.5f), 0f);
        }

        if (_stateTimer <= 0f)
        {
            State = SentinelState.Strike;
            _stateTimer = 0.34f;
        }
    }

    private void UpdateStrike(float dt)
    {
        _stateTimer -= dt;
        if (!_strikeDealt && _stateTimer <= 0.22f)
        {
            _strikeDealt = true;
            float dist = GlobalPosition.DistanceTo(_player.GlobalPosition);
            if (dist <= 2.75f)
            {
                bool parried = _player.ReceiveEnemyStrike(22f);
                if (parried)
                {
                    _vfx.SpawnSparkBurst(GlobalPosition + Vector3.Up * 1.35f + Transform.Basis.Z * 0.7f, new Color(1.0f, 0.78f, 0.28f), 24);
                    _vfx.TriggerHitStop(0.075f);
                    State = SentinelState.Staggered;
                    _stateTimer = 1.85f;
                    return;
                }
                _vfx.SpawnBloodDecal(_player.GlobalPosition);
            }
        }

        if (_stateTimer <= 0f)
            State = SentinelState.Pursue;
    }

    private void UpdateShadowThrall(float dt)
    {
        bool concealed = _player.Shadows.AreShadowsConcealed;
        Visible = !concealed;
        SetPhysicsProcess(true);
        if (concealed)
        {
            Velocity = Vector3.Zero;
            return;
        }

        Vector3 followTarget = _player.GlobalPosition + (-_player.GlobalTransform.Basis.Z * 2.6f) + (_player.GlobalTransform.Basis.X * 1.4f);
        Vector3 offset = followTarget - GlobalPosition;
        offset.Y = 0f;

        if (offset.Length() > 0.85f)
        {
            Vector3 dir = offset.Normalized();
            float targetYaw = Mathf.Atan2(dir.X, dir.Z);
            Rotation = new Vector3(0f, Mathf.LerpAngle(Rotation.Y, targetYaw, dt * 8f), 0f);
            Velocity = new Vector3(dir.X * 4.2f, Velocity.Y, dir.Z * 4.2f);
        }
        else
        {
            Velocity = new Vector3(0f, Velocity.Y, 0f);
        }
    }

    public CombatHitResult ReceivePlayerStrike(float baseDmg, int bladeSkill, StrikeDirection dir)
    {
        bool isStaggered = State == SentinelState.Staggered;
        float armor = isStaggered ? 0.05f : 0.28f;
        var res = CombatMath.ResolveStrike(new CombatHitInput(
            BaseWeaponDamage: baseDmg,
            WeaponSkillLevel: bladeSkill,
            Direction: dir,
            Zone: HitZone.Torso,
            TargetBlocking: false,
            TargetInParryWindow: false,
            TargetArmorMitigation: armor,
            BleedChanceBase: 0.45f), _rng);

        CurrentHp = Mathf.Max(0f, CurrentHp - res.HealthDamage);
        Posture = Mathf.Max(0f, Posture - res.PostureDamage);

        Vector3 hitPos = GlobalPosition + Vector3.Up * 1.25f;
        _vfx.SpawnSparkBurst(hitPos, isStaggered ? new Color(1.0f, 0.25f, 0.15f) : new Color(1.0f, 0.72f, 0.35f), 14);
        _vfx.SpawnBloodDecal(GlobalPosition);
        _vfx.TriggerHitStop(isStaggered ? 0.065f : 0.035f);

        if (CurrentHp <= 0f)
        {
            State = SentinelState.DefeatedAwaitingExtraction;
            if (_visualRoot != null)
                _visualRoot.RotationDegrees = new Vector3(-84f, 0f, 10f);
            return res;
        }

        if (Posture <= 0f || res.TriggeredStagger)
        {
            State = SentinelState.Staggered;
            _stateTimer = 1.4f;
        }
        return res;
    }

    public bool TryExtractAsShadow()
    {
        if (State != SentinelState.DefeatedAwaitingExtraction) return false;
        if (!_player.Shadows.TryExtract("hollow_sentinel", "Hollow Sentinel", 3, _player.Skills.GetLevel("soul_capacity"), out var thrall))
            return false;

        BoundThrallId = thrall!.Id;
        CurrentHp = MaxHp;
        State = SentinelState.ShadowThrallActive;

        if (_visualRoot != null)
        {
            _visualRoot.RotationDegrees = Vector3.Zero;
            ApplyShadowThrallShader(_visualRoot);
        }

        _vfx.SpawnSparkBurst(GlobalPosition + Vector3.Up * 1.1f, new Color(0.42f, 0.22f, 1.0f), 32);
        _player.Skills.Practice("shadow_mastery", 35f);
        _player.Shadows.EruptFromShadow();
        return true;
    }

    private static void ApplyShadowThrallShader(Node node)
    {
        var shader = GD.Load<Shader>("res://src/Shaders/shadow_thrall.gdshader");
        var mat = new ShaderMaterial { Shader = shader };

        void Walk(Node n)
        {
            if (n is MeshInstance3D mi)
                mi.MaterialOverride = mat;
            foreach (Node child in n.GetChildren())
                Walk(child);
        }
        Walk(node);
    }

    private void AnimateLimbs(float dt)
    {
        if (_torso == null || _rightArm == null || _leftArm == null || _head == null) return;
        if (State == SentinelState.DefeatedAwaitingExtraction) return;

        float breath = Mathf.Sin(_animTime * 2.6f) * 0.04f;
        Vector3 rTarget = new(0.18f, 0f, 0f);
        Vector3 lTarget = new(0.22f, 0.25f, 0f);
        Vector3 tTarget = new(breath, 0f, 0f);

        switch (State)
        {
            case SentinelState.Windup:
                rTarget = new Vector3(-1.85f, 0f, -0.35f);
                tTarget = new Vector3(-0.18f, -0.38f, 0f);
                break;
            case SentinelState.Strike:
                rTarget = new Vector3(1.15f, 0f, 0.28f);
                tTarget = new Vector3(0.25f, 0.45f, 0f);
                break;
            case SentinelState.Staggered:
                tTarget = new Vector3(-0.32f, 0f, 0.14f);
                lTarget = new Vector3(-0.35f, -0.4f, -0.4f);
                break;
            case SentinelState.ShadowThrallActive:
                tTarget = new Vector3(breath * 1.4f, 0f, 0f);
                rTarget = new Vector3(0.32f + breath, 0f, 0f);
                break;
        }

        _rightArm.Rotation = _rightArm.Rotation.Lerp(rTarget, dt * 12f);
        _leftArm.Rotation = _leftArm.Rotation.Lerp(lTarget, dt * 10f);
        _torso.Rotation = _torso.Rotation.Lerp(tTarget, dt * 10f);
    }
}
