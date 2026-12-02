using Godot;

namespace AshenSpire.Game;

/// <summary>
/// Stable atmospheric lighting &amp; particles for dark medieval halls.
/// Particles &amp; brazier fill lights disable shadow casting to prevent erratic strobing shadows.
/// </summary>
public partial class CombatVfxManager : Node3D
{
    private Texture2D? _bloodTexture;
    private readonly RandomNumberGenerator _rng = new();

    public override void _Ready() => _rng.Randomize();

    public async void TriggerHitStop(float durationSeconds = 0.048f)
    {
        Engine.TimeScale = 0.08;
        await ToSignal(GetTree().CreateTimer(durationSeconds, processAlways: true, processInPhysics: false, ignoreTimeScale: true), SceneTreeTimer.SignalName.Timeout);
        Engine.TimeScale = 1.0;
    }

    public void SpawnBloodDecal(Vector3 worldPos)
    {
        _bloodTexture ??= CreateProceduralBloodSplatterTexture();
        var decal = new Decal
        {
            TextureAlbedo = _bloodTexture,
            Size = new Vector3(_rng.RandfRange(0.75f, 1.45f), 0.6f, _rng.RandfRange(0.75f, 1.45f)),
            Modulate = new Color(0.52f, 0.03f, 0.04f, 0.92f),
            AlbedoMix = 1.0f,
            Position = new Vector3(worldPos.X, 0.05f, worldPos.Z),
            Rotation = new Vector3(0f, _rng.RandfRange(0f, Mathf.Tau), 0f)
        };
        AddChild(decal);
    }

    public void SpawnSparkBurst(Vector3 worldPos, Color sparkColor, int count = 18)
    {
        var particles = new CpuParticles3D
        {
            Position = worldPos,
            CastShadow = GeometryInstance3D.ShadowCastingSetting.Off,
            OneShot = true,
            Explosiveness = 0.95f,
            Amount = count,
            Lifetime = 0.42f,
            Direction = Vector3.Up,
            Spread = 160f,
            InitialVelocityMin = 2.5f,
            InitialVelocityMax = 6.2f,
            Gravity = new Vector3(0f, -9.8f, 0f),
            ScaleAmountMin = 0.025f,
            ScaleAmountMax = 0.055f,
            Mesh = new BoxMesh { Size = Vector3.One }
        };
        particles.MaterialOverride = new StandardMaterial3D
        {
            AlbedoColor = sparkColor,
            EmissionEnabled = true,
            Emission = sparkColor,
            EmissionEnergyMultiplier = 5.5f,
            Roughness = 0.2f
        };
        AddChild(particles);
        particles.Emitting = true;
    }

    private static ImageTexture CreateProceduralBloodSplatterTexture()
    {
        const int size = 128;
        var img = Image.CreateEmpty(size, size, false, Image.Format.Rgba8);
        var center = new Vector2(size * 0.5f, size * 0.5f);
        for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
        {
            Vector2 p = new Vector2(x, y) - center;
            float dist = p.Length() / (size * 0.45f);
            float angle = Mathf.Atan2(p.Y, p.X);
            float edge = 0.62f + Mathf.Sin(angle * 5f) * 0.16f + Mathf.Cos(angle * 9f) * 0.09f;
            float alpha = dist < edge ? Mathf.Clamp((edge - dist) * 4.5f, 0f, 1f) : 0f;
            img.SetPixel(x, y, new Color(0.75f, 0.05f, 0.06f, alpha));
        }
        return ImageTexture.CreateFromImage(img);
    }
    public void AttachBrazierFire(Node3D brazierNode)
    {
        // Glowing coal bed inside chalice
        var coals = new MeshInstance3D
        {
            Position = new Vector3(0f, 1.02f, 0f),
            CastShadow = GeometryInstance3D.ShadowCastingSetting.Off,
            Mesh = new SphereMesh { Radius = 0.34f, Height = 0.24f }
        };
        coals.MaterialOverride = new StandardMaterial3D
        {
            AlbedoColor = new Color(0.08f, 0.03f, 0.02f),
            EmissionEnabled = true,
            Emission = new Color(1.0f, 0.34f, 0.05f),
            EmissionEnergyMultiplier = 3.2f,
            Roughness = 0.9f
        };
        brazierNode.AddChild(coals);

        // Rising soft sphere embers (zero shadow casting!)
        var embers = new CpuParticles3D
        {
            Position = new Vector3(0f, 1.12f, 0f),
            CastShadow = GeometryInstance3D.ShadowCastingSetting.Off,
            Amount = 20,
            Lifetime = 1.7f,
            Direction = Vector3.Up,
            Spread = 16f,
            InitialVelocityMin = 0.45f,
            InitialVelocityMax = 1.10f,
            Gravity = new Vector3(0f, 0.22f, 0f),
            ScaleAmountMin = 0.010f,
            ScaleAmountMax = 0.022f,
            Mesh = new SphereMesh { Radius = 0.5f, Height = 1.0f, RadialSegments = 6, Rings = 4 }
        };
        embers.MaterialOverride = new StandardMaterial3D
        {
            AlbedoColor = new Color(1.0f, 0.52f, 0.14f),
            EmissionEnabled = true,
            Emission = new Color(1.0f, 0.42f, 0.08f),
            EmissionEnergyMultiplier = 4.0f
        };
        brazierNode.AddChild(embers);

        // Warm, localized firelight (matte contrast, zero erratic shadows)
        var light = new OmniLight3D
        {
            Position = new Vector3(0f, 1.50f, 0f),
            LightColor = new Color(1.0f, 0.54f, 0.22f),
            LightEnergy = 2.15f,
            OmniRange = 11.5f,
            OmniAttenuation = 1.65f,
            ShadowEnabled = false
        };
        brazierNode.AddChild(light);
    }
}
