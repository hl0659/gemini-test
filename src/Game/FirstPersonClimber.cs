using Godot;
using AshenSpire.SimCore;

namespace AshenSpire.Game;

/// <summary>
/// Weighted first-person climber explorer controller with subtle lantern fill,
/// smooth head-bob, Daggerfall Levitate traversal, and [F2] Laptop/High graphics toggle.
/// </summary>
public partial class FirstPersonClimber : CharacterBody3D
{
    [Export] public float WalkSpeed { get; set; } = 5.4f;
    [Export] public float SprintSpeed { get; set; } = 8.8f;
    [Export] public float JumpVelocity { get; set; } = 5.2f;
    [Export] public float MouseSensitivity { get; set; } = 0.0022f;

    private Node3D _head = null!;
    private Camera3D _camera = null!;
    private OmniLight3D _torchLight = null!;
    private float _gravity = ProjectSettings.GetSetting("physics/3d/default_gravity").AsSingle();
    private float _bobTimer;
    private float _baseHeadY;
    private float _breathTime;

    public bool IsLevitating { get; private set; }
    public bool HighQualityEnabled { get; private set; } = true;
    public bool HudVisible { get; private set; } = true;
    public SkillBook Skills { get; } = new(awakened: true);
    public ShadowLegion Shadows { get; } = new();

    public bool ReceiveEnemyStrike(float damage) => false;

    public override void _Ready()
    {
        _head = GetNode<Node3D>("Head");
        _camera = GetNode<Camera3D>("Head/Camera3D");
        _torchLight = GetNode<OmniLight3D>("Head/TorchLight");
        _baseHeadY = _head.Position.Y;

        bool isAutoCapture = OS.GetCmdlineUserArgs().Any(a => a.StartsWith("--capture-frame=", StringComparison.Ordinal));
        if (!isAutoCapture)
            Input.MouseMode = Input.MouseModeEnum.Captured;
    }

    public void SetLookPose(Vector3 worldPos, float yawDegrees, float pitchDegrees)
    {
        GlobalPosition = worldPos;
        RotationDegrees = new Vector3(0f, yawDegrees, 0f);
        _head.RotationDegrees = new Vector3(pitchDegrees, 0f, 0f);
    }

    public override void _UnhandledInput(InputEvent @event)
    {
        if (@event is InputEventMouseMotion motion && Input.MouseMode == Input.MouseModeEnum.Captured)
        {
            RotateY(-motion.Relative.X * MouseSensitivity);
            float nextPitch = Mathf.Clamp(_head.Rotation.X - motion.Relative.Y * MouseSensitivity, -1.42f, 1.42f);
            _head.Rotation = new Vector3(nextPitch, 0f, 0f);
        }
        else if (@event.IsActionPressed("ui_cancel"))
        {
            Input.MouseMode = Input.MouseMode == Input.MouseModeEnum.Captured
                ? Input.MouseModeEnum.Visible
                : Input.MouseModeEnum.Captured;
        }
        else if (@event.IsActionPressed("spell_cast"))
        {
            IsLevitating = !IsLevitating;
            Skills.Practice("ruin_sorcery", 10f);
        }
        else if (@event is InputEventKey key && key.Pressed && !key.Echo)
        {
            if (key.Keycode == Key.F2)
                ToggleGraphicsQuality();
            else if (key.Keycode == Key.H)
                HudVisible = !HudVisible;
        }
    }

    private void ToggleGraphicsQuality()
    {
        HighQualityEnabled = !HighQualityEnabled;
        if (GetTree().CurrentScene.GetNodeOrNull<WorldEnvironment>("WorldEnvironment")?.Environment is { } env)
        {
            env.SdfgiEnabled = HighQualityEnabled;
            env.SsilEnabled = HighQualityEnabled;
            env.VolumetricFogEnabled = HighQualityEnabled;
        }
        GetViewport().Msaa3D = HighQualityEnabled ? Viewport.Msaa.Msaa2X : Viewport.Msaa.Disabled;
    }

    public override void _PhysicsProcess(double delta)
    {
        float dt = (float)delta;
        _breathTime += dt * 2.0f;
        _torchLight.LightEnergy = 0.72f + Mathf.Sin(_breathTime) * 0.04f;

        Vector3 velocity = Velocity;
        if (IsLevitating)
        {
            float vertical = 0f;
            if (Input.IsActionPressed("jump")) vertical += 5.5f;
            if (Input.IsActionPressed("sprint")) vertical -= 4.5f;
            velocity.Y = Mathf.Lerp(velocity.Y, vertical, dt * 6f);
        }
        else
        {
            if (!IsOnFloor()) velocity.Y -= _gravity * dt;
            else if (Input.IsActionJustPressed("jump")) velocity.Y = JumpVelocity;
        }

        Vector2 inputDir = Input.GetVector("move_left", "move_right", "move_forward", "move_backward");
        Vector3 wishDir = (Transform.Basis * new Vector3(inputDir.X, 0f, inputDir.Y)).Normalized();
        float targetSpeed = Input.IsActionPressed("sprint") && !IsLevitating ? SprintSpeed : WalkSpeed;
        if (IsLevitating) targetSpeed *= 1.55f;

        if (wishDir != Vector3.Zero)
        {
            velocity.X = Mathf.Lerp(velocity.X, wishDir.X * targetSpeed, dt * 10f);
            velocity.Z = Mathf.Lerp(velocity.Z, wishDir.Z * targetSpeed, dt * 10f);
        }
        else
        {
            velocity.X = Mathf.Lerp(velocity.X, 0f, dt * 12f);
            velocity.Z = Mathf.Lerp(velocity.Z, 0f, dt * 12f);
        }

        Velocity = velocity;
        MoveAndSlide();

        float horizSpeed = new Vector2(velocity.X, velocity.Z).Length();
        if (IsOnFloor() && horizSpeed > 0.25f)
        {
            _bobTimer += dt * (4.2f + horizSpeed * 1.1f);
            _head.Position = new Vector3(0f, _baseHeadY + Mathf.Sin(_bobTimer * 2f) * 0.025f, 0f);
        }
        else
        {
            _head.Position = _head.Position.Lerp(new Vector3(0f, _baseHeadY, 0f), dt * 8f);
        }
    }
}
