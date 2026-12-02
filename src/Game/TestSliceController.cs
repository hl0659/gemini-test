using Godot;

namespace AshenSpire.Game;

/// <summary>
/// Builds "The Fallen Vanguard's Sanctum" (Floor 1 Awakening Shrine):
///   - Compression entry vestibule -> 28m x 36m x 12.6m cathedral nave
///   - Upper clerestory walkways, shattered 10m Gothic Rose Window, Abyssal Runic Altar on raised Dais
///   - Diagonal translucent God-Ray beams, swaying tattered vanguard banners, overturned pews, grave swords, roots
///   - Laptop-friendly lighting by default ([F2] toggles Ultra GI)
/// </summary>
public partial class TestSliceController : Node3D
{
    private FirstPersonClimber _player = null!;
    private CombatVfxManager _vfx = null!;
    private Label _hintLabel = null!;

    private ShaderMaterial _stoneTriplanarMat = null!;
    private ShaderMaterial _floorPuddleMat = null!;
    private ShaderMaterial _bannerClothMat = null!;
    private ShaderMaterial _godRayMat = null!;
    private StandardMaterial3D _agedWoodMat = null!;
    private StandardMaterial3D _rustedIronMat = null!;
    private StandardMaterial3D _abyssalRuneMat = null!;
    private StandardMaterial3D _rootBarkMat = null!;

    private string? _capturePath;
    private string _cameraAngle = "entrance";
    private int _framesRendered;
    private bool _captureTriggered;

    public override void _Ready()
    {
        _player = GetNode<FirstPersonClimber>("FirstPersonClimber");
        _vfx = GetNode<CombatVfxManager>("CombatVfxManager");
        _hintLabel = GetNode<Label>("CanvasLayer/HintLabel");

        // Default to Ultra GI for desktop (press [F2] anytime to switch to Laptop mode)
        GetViewport().Msaa3D = Viewport.Msaa.Msaa2X;

        BuildMaterials();
        BuildFallenVanguardSanctum();

        foreach (string arg in OS.GetCmdlineUserArgs())
        {
            if (arg.StartsWith("--capture-frame=", StringComparison.Ordinal))
                _capturePath = arg["--capture-frame=".Length..];
            else if (arg.StartsWith("--angle=", StringComparison.Ordinal))
                _cameraAngle = arg["--angle=".Length..];
        }

        switch (_cameraAngle)
        {
            case "altar":
                _player.SetLookPose(new Vector3(-3.2f, 1.1f, -5.8f), -22f, 8f);
                break;
            case "gallery":
                _player.SetLookPose(new Vector3(-8.2f, 7.2f, 4.0f), -52f, -14f);
                break;
            case "nave":
                _player.SetLookPose(new Vector3(0.0f, 1.1f, 9.5f), 0f, 8f);
                break;
            default: // "entrance" — compression vestibule looking down the monumental nave
                _player.SetLookPose(new Vector3(0.0f, 1.1f, 13.8f), 0f, 6f);
                break;
        }
    }

    public override void _Process(double delta)
    {
        _hintLabel.Visible = _player.HudVisible;
        if (_player.HudVisible)
        {
            _hintLabel.Text =
                $"FALLEN VANGUARD'S SANCTUM (FLOOR I)  |  [WASD] Move  [Q] Levitate ({(_player.IsLevitating ? "ON" : "OFF")})  " +
                $"[F2] Quality: {(_player.HighQualityEnabled ? "ULTRA GI" : "LAPTOP")}  [H] Hide HUD";
        }

        if (_capturePath != null && !_captureTriggered)
        {
            _framesRendered++;
            if (_framesRendered >= 14)
            {
                _captureTriggered = true;
                CallDeferred(nameof(CaptureFrameAndQuit));
            }
        }
    }

    private async void CaptureFrameAndQuit()
    {
        await ToSignal(RenderingServer.Singleton, RenderingServer.SignalName.FramePostDraw);
        Image img = GetViewport().GetTexture().GetImage();
        Error err = img.SavePng(_capturePath!);
        GD.Print($"GODOT_CAPTURE_STATUS:{err}:{_capturePath}");
        GetTree().Quit(err == Error.Ok ? 0 : 1);
    }

    private void BuildMaterials()
    {
        var stoneShader = GD.Load<Shader>("res://src/Shaders/stone_triplanar_blend.gdshader");
        _stoneTriplanarMat = new ShaderMaterial { Shader = stoneShader };
        _stoneTriplanarMat.SetShaderParameter("stone_albedo", GD.Load<Texture2D>("res://assets/pbr/textures/stone_wall/albedo.jpg"));
        _stoneTriplanarMat.SetShaderParameter("stone_normal", GD.Load<Texture2D>("res://assets/pbr/textures/stone_wall/normal.jpg"));
        _stoneTriplanarMat.SetShaderParameter("stone_rough", GD.Load<Texture2D>("res://assets/pbr/textures/stone_wall/roughness.jpg"));
        _stoneTriplanarMat.SetShaderParameter("stone_ao", GD.Load<Texture2D>("res://assets/pbr/textures/stone_wall/ao.jpg"));
        _stoneTriplanarMat.SetShaderParameter("grime_albedo", GD.Load<Texture2D>("res://assets/pbr/textures/mud_grime/albedo.jpg"));
        _stoneTriplanarMat.SetShaderParameter("grime_normal", GD.Load<Texture2D>("res://assets/pbr/textures/mud_grime/normal.jpg"));
        _stoneTriplanarMat.SetShaderParameter("grime_rough", GD.Load<Texture2D>("res://assets/pbr/textures/mud_grime/roughness.jpg"));
        _stoneTriplanarMat.SetShaderParameter("tile_scale", 0.34f);
        _stoneTriplanarMat.SetShaderParameter("grime_height", 1.8f);

        var floorShader = GD.Load<Shader>("res://src/Shaders/floor_puddle_blend.gdshader");
        _floorPuddleMat = new ShaderMaterial { Shader = floorShader };
        _floorPuddleMat.SetShaderParameter("cobble_albedo", GD.Load<Texture2D>("res://assets/pbr/textures/cobble_floor/albedo.jpg"));
        _floorPuddleMat.SetShaderParameter("cobble_normal", GD.Load<Texture2D>("res://assets/pbr/textures/cobble_floor/normal.jpg"));
        _floorPuddleMat.SetShaderParameter("cobble_rough", GD.Load<Texture2D>("res://assets/pbr/textures/cobble_floor/roughness.jpg"));
        _floorPuddleMat.SetShaderParameter("cobble_ao", GD.Load<Texture2D>("res://assets/pbr/textures/cobble_floor/ao.jpg"));
        _floorPuddleMat.SetShaderParameter("cobble_disp", GD.Load<Texture2D>("res://assets/pbr/textures/cobble_floor/disp.jpg"));
        _floorPuddleMat.SetShaderParameter("mud_albedo", GD.Load<Texture2D>("res://assets/pbr/textures/mud_grime/albedo.jpg"));
        _floorPuddleMat.SetShaderParameter("mud_normal", GD.Load<Texture2D>("res://assets/pbr/textures/mud_grime/normal.jpg"));
        _floorPuddleMat.SetShaderParameter("mud_rough", GD.Load<Texture2D>("res://assets/pbr/textures/mud_grime/roughness.jpg"));

        _bannerClothMat = new ShaderMaterial { Shader = GD.Load<Shader>("res://src/Shaders/tattered_banner.gdshader") };
        _godRayMat = new ShaderMaterial { Shader = GD.Load<Shader>("res://src/Shaders/god_ray_shaft.gdshader") };

        _agedWoodMat = LoadStandardPbr("aged_wood", 2.2f, 0.0f);
        _rustedIronMat = LoadStandardPbr("rusted_iron", 1.8f, 0.85f);
        _rootBarkMat = LoadStandardPbr("mud_grime", 1.4f, 0.0f);
        _rootBarkMat.AlbedoColor = new Color(0.45f, 0.38f, 0.32f);

        _abyssalRuneMat = new StandardMaterial3D
        {
            AlbedoColor = new Color(0.18f, 0.05f, 0.35f),
            EmissionEnabled = true,
            Emission = new Color(0.52f, 0.22f, 1.0f),
            EmissionEnergyMultiplier = 4.2f,
            Roughness = 0.3f
        };
    }

    private static StandardMaterial3D LoadStandardPbr(string folder, float uvScale, float metallic) =>
        new()
        {
            AlbedoTexture = GD.Load<Texture2D>($"res://assets/pbr/textures/{folder}/albedo.jpg"),
            NormalEnabled = true,
            NormalTexture = GD.Load<Texture2D>($"res://assets/pbr/textures/{folder}/normal.jpg"),
            NormalScale = 1.25f,
            RoughnessTexture = GD.Load<Texture2D>($"res://assets/pbr/textures/{folder}/roughness.jpg"),
            AOEnabled = true,
            AOTexture = GD.Load<Texture2D>($"res://assets/pbr/textures/{folder}/ao.jpg"),
            Metallic = metallic,
            Uv1Scale = new Vector3(uvScale, uvScale, uvScale),
            Uv1Triplanar = true
        };

    private void BuildFallenVanguardSanctum()
    {
        var sanctum = new Node3D { Name = "FallenVanguardSanctum" };
        AddChild(sanctum);

        var wallScene = LoadScene("res://assets/kits/sculpt_wall_4m.glb");
        var archScene = LoadScene("res://assets/kits/sculpt_arch_4m.glb");
        var vaultScene = LoadScene("res://assets/kits/sculpt_vault_4m.glb");
        var stairsScene = LoadScene("res://assets/kits/sculpt_stairs_4m.glb");
        var pillar12Scene = LoadScene("res://assets/kits/cathedral_pillar_12m.glb");
        var soaringArchScene = LoadScene("res://assets/kits/soaring_arch_7m.glb");
        var roseScene = LoadScene("res://assets/kits/rose_window_10m.glb");
        var altarScene = LoadScene("res://assets/kits/abyssal_altar.glb");
        var bannerScene = LoadScene("res://assets/kits/tattered_banner.glb");
        var pewScene = LoadScene("res://assets/kits/timber_pew.glb");
        var rootsScene = LoadScene("res://assets/kits/gnarled_roots.glb");
        var brazierScene = LoadScene("res://assets/kits/smooth_brazier.glb");

        // 1. Main Cathedral Floor (28m x 36m: X in [-14..14], Z in [-18..18])
        var floorBody = new StaticBody3D { Name = "CathedralFloor" };
        floorBody.AddChild(new MeshInstance3D
        {
            MaterialOverride = _floorPuddleMat,
            Mesh = new PlaneMesh { Size = new Vector2(28.5f, 36.5f), SubdivideWidth = 24, SubdivideDepth = 32 }
        });
        floorBody.AddChild(new CollisionShape3D
        {
            Position = new Vector3(0f, -0.25f, 0f),
            Shape = new BoxShape3D { Size = new Vector3(28.5f, 0.5f, 36.5f) }
        });
        sanctum.AddChild(floorBody);

        // 2. Compression Entry Vestibule (Z = +12..+18) framing the grand reveal
        SpawnWithMaterial(sanctum, archScene, new Vector3(0f, 0f, 12f), 0f, _stoneTriplanarMat);
        foreach (float vx in new[] { -4f, 4f, -8f, 8f, -12f, 12f })
            SpawnWithMaterial(sanctum, wallScene, new Vector3(vx, 0f, 12f), 0f, _stoneTriplanarMat);
        // Low vestibule roof slab at Y=4.8m for compression -> release!
        sanctum.AddChild(new MeshInstance3D
        {
            Position = new Vector3(0f, 4.9f, 15.2f),
            MaterialOverride = _stoneTriplanarMat,
            Mesh = new BoxMesh { Size = new Vector3(12f, 0.4f, 6.4f) }
        });

        // 3. Monumental Double-Tier Perimeter Walls (0..12.2m tall, world-space triplanar hides seams!)
        float[] xs = [-12f, -8f, -4f, 0f, 4f, 8f, 12f];
        float[] zs = [-16f, -12f, -8f, -4f, 0f, 4f, 8f, 12f, 16f];
        foreach (float tierY in new[] { 0f, 4.8f, 8.2f })
        {
            foreach (float x in xs)
            {
                // Leave central 8m North Apse open at upper tiers for the 10m Shattered Rose Window!
                bool isRoseOpening = tierY > 0.5f && MathF.Abs(x) <= 2.5f;
                if (!isRoseOpening)
                    SpawnWithMaterial(sanctum, wallScene, new Vector3(x, tierY, -18f), 0f, _stoneTriplanarMat);
                SpawnWithMaterial(sanctum, wallScene, new Vector3(x, tierY, 18f), 180f, _stoneTriplanarMat);
            }
            foreach (float z in zs)
            {
                SpawnWithMaterial(sanctum, wallScene, new Vector3(-14f, tierY, z), 90f, _stoneTriplanarMat);
                SpawnWithMaterial(sanctum, wallScene, new Vector3(14f, tierY, z), -90f, _stoneTriplanarMat);
            }
        }
        // Seal corner junctions cleanly with 12m corner buttresses
        foreach (float cx in new[] { -13.8f, 13.8f })
        foreach (float cz in new[] { -17.8f, 17.8f })
            SpawnWithMaterial(sanctum, pillar12Scene, new Vector3(cx, 0f, cz), 0f, _stoneTriplanarMat);

        // 4. Colossal 10m Shattered Rose Window in the North Apse (Z = -17.6, Y = 2.6)
        SpawnWithMaterial(sanctum, roseScene, new Vector3(0f, 2.6f, -17.6f), 0f, _stoneTriplanarMat);

        // 5. Soaring 12m Cathedral Nave Colonnade & Upper Clerestory Gallery (X = +-5.5m)
        float[] naveZs = [8f, 2f, -4f, -10f];
        foreach (float nz in naveZs)
        {
            SpawnWithMaterial(sanctum, pillar12Scene, new Vector3(-5.5f, 0f, nz), 0f, _stoneTriplanarMat);
            SpawnWithMaterial(sanctum, pillar12Scene, new Vector3(5.5f, 0f, nz), 0f, _stoneTriplanarMat);
        }
        foreach (float az in new[] { 5f, -1f, -7f })
        {
            SpawnWithMaterial(sanctum, soaringArchScene, new Vector3(-5.5f, 0f, az), 90f, _stoneTriplanarMat);
            SpawnWithMaterial(sanctum, soaringArchScene, new Vector3(5.5f, 0f, az), -90f, _stoneTriplanarMat);
            // Upper Clerestory Arches (Y = 6.2m -> 13.2m)
            SpawnWithMaterial(sanctum, soaringArchScene, new Vector3(-5.5f, 6.2f, az), 90f, _stoneTriplanarMat);
            SpawnWithMaterial(sanctum, soaringArchScene, new Vector3(5.5f, 6.2f, az), -90f, _stoneTriplanarMat);
        }

        // Upper Clerestory Side Gallery Walkways (walkable / levitate-accessible at Y=6.2m!)
        foreach (float sideX in new[] { -9.8f, 9.8f })
        {
            var gallery = new StaticBody3D { Name = sideX < 0 ? "WestGallery" : "EastGallery" };
            gallery.AddChild(new MeshInstance3D
            {
                Position = new Vector3(sideX, 6.2f, -1f),
                MaterialOverride = _stoneTriplanarMat,
                Mesh = new BoxMesh { Size = new Vector3(7.8f, 0.36f, 26.0f) }
            });
            gallery.AddChild(new CollisionShape3D
            {
                Position = new Vector3(sideX, 6.2f, -1f),
                Shape = new BoxShape3D { Size = new Vector3(7.8f, 0.36f, 26.0f) }
            });
            sanctum.AddChild(gallery);
        }

        // 6. Soaring 12.6m Vaulted Ceiling (Y offset +7.0m) with Twin Broken Skylight Oculi
        for (float vx = -12f; vx <= 12f; vx += 4f)
        for (float vz = -16f; vz <= 12f; vz += 4f)
        {
            bool isOculus = MathF.Abs(vx) <= 2.5f && (MathF.Abs(vz + 12f) <= 2.5f || MathF.Abs(vz) <= 2.5f);
            if (isOculus) continue;

            SpawnWithMaterial(sanctum, vaultScene, new Vector3(vx, 7.0f, vz), 0f, _stoneTriplanarMat);
            sanctum.AddChild(new MeshInstance3D
            {
                Position = new Vector3(vx, 12.55f, vz),
                MaterialOverride = _stoneTriplanarMat,
                Mesh = new BoxMesh { Size = new Vector3(4.15f, 0.35f, 4.15f) }
            });
        }

        // 7. Distant Exterior Tower Buttress Silhouettes rising above the cathedral roof
        foreach (var (tx, ty, tz, sx, sy, sz) in new[]
        {
            (-9f, 18f, -28f, 3.8f, 24f, 3.8f),
            (10f, 20f, -31f, 4.2f, 28f, 4.2f),
            (0f, 25f, -38f, 7.5f, 34f, 4.5f),
            (-16f, 16f, -12f, 3.5f, 20f, 3.5f),
            (16f, 16f, -8f, 3.5f, 20f, 3.5f),
        })
        {
            sanctum.AddChild(new MeshInstance3D
            {
                Position = new Vector3(tx, ty, tz),
                MaterialOverride = _stoneTriplanarMat,
                Mesh = new BoxMesh { Size = new Vector3(sx, sy, sz) }
            });
        }

        // 8. Grand North Sanctuary Dais (+1.6m raised) & Hero Abyssal Runic Altar
        var dais = new StaticBody3D { Name = "SanctuaryDais" };
        dais.AddChild(new MeshInstance3D
        {
            Position = new Vector3(0f, 0.80f, -14.2f),
            MaterialOverride = _stoneTriplanarMat,
            Mesh = new BoxMesh { Size = new Vector3(28.0f, 1.60f, 7.6f) }
        });
        dais.AddChild(new CollisionShape3D
        {
            Position = new Vector3(0f, 0.80f, -14.2f),
            Shape = new BoxShape3D { Size = new Vector3(28.0f, 1.60f, 7.6f) }
        });
        dais.AddChild(new MeshInstance3D
        {
            Position = new Vector3(0f, 1.605f, -14.2f),
            MaterialOverride = _floorPuddleMat,
            Mesh = new PlaneMesh { Size = new Vector2(28.0f, 7.6f), SubdivideWidth = 12, SubdivideDepth = 4 }
        });
        sanctum.AddChild(dais);

        foreach (float sx in new[] { -4f, 0f, 4f })
        {
            var st = SpawnWithMaterial(sanctum, stairsScene, new Vector3(sx, 0f, -9.2f), 0f, _stoneTriplanarMat);
            if (st != null) st.Scale = new Vector3(1.0f, 1.35f, 1.0f);
        }

        // Hero Abyssal Altar centerpiece on the Dais
        var altar = SpawnKit(sanctum, altarScene, new Vector3(0f, 1.60f, -13.6f), 0f);
        if (altar != null)
        {
            altar.Scale = Vector3.One * 1.18f;
            ApplyAltarMaterials(altar);

            // Subtle pulsing violet Abyssal Awakening aura at the altar fissures
            var altarLight = new OmniLight3D
            {
                Position = new Vector3(0f, 2.3f, 0.4f),
                LightColor = new Color(0.55f, 0.28f, 1.0f),
                LightEnergy = 2.6f,
                OmniRange = 9.5f,
                OmniAttenuation = 1.6f,
                ShadowEnabled = false
            };
            altar.AddChild(altarLight);
        }

        // 9. Environmental Storytelling: Grave Swords, Banners, Overturned Pews, Roots, Clutter
        AddSanctumStorytelling(sanctum, bannerScene, pewScene, rootsScene, brazierScene);

        // 10. Chiaroscuro Lighting & Diagonal God-Ray Cones (Laptop Friendly!)
        AddSanctumLightingAndGodRays(sanctum);
    }

    private void AddSanctumStorytelling(Node3D sanctum, PackedScene? bannerScene, PackedScene? pewScene, PackedScene? rootsScene, PackedScene? brazierScene)
    {
        // Tattered crimson Vanguard Banners hanging along the high nave columns
        foreach (float bz in new[] { 8f, 2f, -4f, -10f })
        {
            foreach (float bx in new[] { -4.45f, 4.45f })
            {
                var banner = SpawnKit(sanctum, bannerScene, new Vector3(bx, 6.1f, bz), bx < 0 ? 90f : -90f);
                if (banner != null)
                {
                    banner.Scale = Vector3.One * 1.1f;
                    ApplyBannerMaterials(banner);
                }
            }
        }

        // Grave-marker rusted longswords planted crookedly into flagstones around the Dais steps
        var swordScene = LoadScene("res://assets/kits/iron_longsword.glb");
        var graveSwords = new (Vector3 pos, Vector3 rotDeg)[]
        {
            (new Vector3(-2.6f, 0.72f, -7.1f), new Vector3(168f, 24f, 10f)),
            (new Vector3(2.9f, 0.75f, -7.4f), new Vector3(172f, -35f, -12f)),
            (new Vector3(-4.2f, 2.35f, -12.1f), new Vector3(165f, 15f, -8f)),
            (new Vector3(3.9f, 2.38f, -12.4f), new Vector3(175f, -50f, 14f)),
        };
        foreach (var (pos, rot) in graveSwords)
        {
            var sw = SpawnWithMaterial(sanctum, swordScene, pos, 0f, _rustedIronMat);
            if (sw != null) sw.RotationDegrees = rot;
        }

        // Cathedral Oak Pews: intact rows on right, shattered/overturned on left from the final stand
        foreach (float pz in new[] { 6.2f, 3.2f, 0.2f, -2.8f })
        {
            SpawnWithMaterial(sanctum, pewScene, new Vector3(2.4f, 0f, pz), 0f, _agedWoodMat);
        }
        var overturned1 = SpawnWithMaterial(sanctum, pewScene, new Vector3(-2.4f, 0.14f, 4.8f), 22f, _agedWoodMat);
        if (overturned1 != null) overturned1.RotationDegrees = new Vector3(78f, 28f, -4f);
        SpawnWithMaterial(sanctum, pewScene, new Vector3(-2.3f, 0f, 1.0f), -16f, _agedWoodMat);
        var overturned2 = SpawnWithMaterial(sanctum, pewScene, new Vector3(-2.8f, 0.12f, -3.2f), -42f, _agedWoodMat);
        if (overturned2 != null) overturned2.RotationDegrees = new Vector3(-76f, -38f, 4f);

        // Twisted Fen Roots bursting down through roof cracks & around left pillars
        foreach (var (rPos, rYaw, rScale) in new[]
        {
            (new Vector3(-2.2f, 12.2f, -10.5f), 25f, 1.35f),
            (new Vector3(2.4f, 12.2f, -11.5f), -40f, 1.25f),
            (new Vector3(-4.9f, 11.8f, 0.5f), 110f, 1.40f),
            (new Vector3(1.8f, 12.2f, 1.6f), 15f, 1.15f),
        })
        {
            var root = SpawnWithMaterial(sanctum, rootsScene, rPos, rYaw, _rootBarkMat);
            if (root != null) root.Scale = Vector3.One * rScale;
        }

        // Warm mortal braziers along the nave & dais (kept localized so cool moonlight dominates)
        foreach (var bPos in new[]
        {
            new Vector3(-3.8f, 0f, 9.5f),
            new Vector3(3.8f, 0f, 9.5f),
            new Vector3(-4.2f, 0f, 1.5f),
            new Vector3(4.2f, 0f, 1.5f),
            new Vector3(-4.6f, 1.6f, -11.8f),
            new Vector3(4.6f, 1.6f, -11.8f),
        })
        {
            var br = SpawnWithMaterial(sanctum, brazierScene, bPos, 0f, _rustedIronMat);
            if (br != null) _vfx.AttachBrazierFire(br);
        }

        // Photo-scanned rubble, crates & wine barrels tucked asymmetrically in aisles
        var boulderScene = LoadScene("res://assets/pbr/models/stone_boulders/stone_boulders.gltf");
        var crateScene = LoadScene("res://assets/pbr/models/wooden_crate/wooden_crate.gltf");
        var barrelScene = LoadScene("res://assets/pbr/models/wooden_barrel/wooden_barrel.gltf");
        var lanternScene = LoadScene("res://assets/pbr/models/medieval_lantern/medieval_lantern.gltf");

        foreach (var (pos, yaw, scl) in new[]
        {
            (new Vector3(-6.2f, 0f, 3.2f), 30f, 1.35f),
            (new Vector3(-7.0f, 0f, 2.2f), 115f, 0.95f),
            (new Vector3(6.4f, 0f, -5.8f), -45f, 1.15f),
            (new Vector3(-5.8f, 1.6f, -14.8f), 70f, 1.20f),
        })
        {
            var b = SpawnKit(sanctum, boulderScene, pos, yaw);
            if (b != null) b.Scale = Vector3.One * scl;
        }

        var c1 = SpawnKit(sanctum, crateScene, new Vector3(7.6f, 0f, 5.2f), 14f);
        if (c1 != null) c1.Scale = Vector3.One * 1.45f;
        var c2 = SpawnKit(sanctum, crateScene, new Vector3(7.6f, 0.58f, 5.2f), 38f);
        if (c2 != null) c2.Scale = Vector3.One * 1.15f;
        SpawnKit(sanctum, barrelScene, new Vector3(8.8f, 0f, 5.9f), -22f);
        SpawnKit(sanctum, barrelScene, new Vector3(9.4f, 0f, 4.9f), 55f);

        var lantern = SpawnKit(sanctum, lanternScene, new Vector3(7.6f, 1.05f, 5.2f), 20f);
        if (lantern != null)
        {
            lantern.Scale = Vector3.One * 1.15f;
            lantern.AddChild(new OmniLight3D
            {
                Position = new Vector3(0f, 0.25f, 0f),
                LightColor = new Color(1.0f, 0.66f, 0.28f),
                LightEnergy = 1.2f,
                OmniRange = 7.0f,
                ShadowEnabled = false
            });
        }
    }

    private void AddSanctumLightingAndGodRays(Node3D sanctum)
    {
        // Soft cool moonlight bounce fill at high nave/gallery level (0.05ms GPU cost!)
        sanctum.AddChild(new DirectionalLight3D
        {
            RotationDegrees = new Vector3(-52f, 24f, 0f),
            LightColor = new Color(0.45f, 0.58f, 0.85f),
            LightEnergy = 0.36f,
            ShadowEnabled = false
        });
        foreach (float skyZ in new[] { 4f, -8f })
        {
            sanctum.AddChild(new OmniLight3D
            {
                Position = new Vector3(0f, 9.2f, skyZ),
                LightColor = new Color(0.48f, 0.64f, 0.96f),
                LightEnergy = 1.65f,
                OmniRange = 22.0f,
                OmniAttenuation = 1.25f,
                ShadowEnabled = false
            });
        }

        // Primary Moonlight Spot pouring diagonally through the shattered Rose Window onto the Altar
        var roseMoon = new SpotLight3D
        {
            Position = new Vector3(0f, 11.2f, -21.5f),
            RotationDegrees = new Vector3(-34f, 0f, 0f),
            LightColor = new Color(0.54f, 0.72f, 1.0f),
            LightEnergy = 26.0f,
            SpotRange = 36.0f,
            SpotAngle = 32.0f,
            SpotAngleAttenuation = 0.55f,
            ShadowEnabled = true
        };
        sanctum.AddChild(roseMoon);

        // Secondary Skylight Shaft illuminating the center nave
        var naveMoon = new SpotLight3D
        {
            Position = new Vector3(0f, 15.0f, 0f),
            RotationDegrees = new Vector3(-84f, 0f, 0f),
            LightColor = new Color(0.50f, 0.68f, 0.98f),
            LightEnergy = 16.0f,
            SpotRange = 22.0f,
            SpotAngle = 28.0f,
            SpotAngleAttenuation = 0.65f,
            ShadowEnabled = true
        };
        sanctum.AddChild(naveMoon);

        // Cheap, dramatic Fresnel God-Ray Cones (0ms raymarching cost!)
        var altarBeam = new MeshInstance3D
        {
            Position = new Vector3(0f, 5.8f, -15.5f),
            RotationDegrees = new Vector3(56f, 0f, 0f),
            CastShadow = GeometryInstance3D.ShadowCastingSetting.Off,
            MaterialOverride = _godRayMat,
            Mesh = new CylinderMesh { TopRadius = 1.4f, BottomRadius = 3.8f, Height = 12.5f, RadialSegments = 20, Rings = 1 }
        };
        sanctum.AddChild(altarBeam);

        var naveBeam = new MeshInstance3D
        {
            Position = new Vector3(0f, 6.8f, -0.4f),
            RotationDegrees = new Vector3(6f, 0f, 0f),
            CastShadow = GeometryInstance3D.ShadowCastingSetting.Off,
            MaterialOverride = _godRayMat,
            Mesh = new CylinderMesh { TopRadius = 1.5f, BottomRadius = 3.6f, Height = 13.5f, RadialSegments = 20, Rings = 1 }
        };
        sanctum.AddChild(naveBeam);

        // Drifting moonlight dust & ash motes
        foreach (var dPos in new[] { new Vector3(0f, 4.2f, -13.5f), new Vector3(0f, 4.8f, 0f) })
        {
            var dust = new CpuParticles3D
            {
                Position = dPos,
                CastShadow = GeometryInstance3D.ShadowCastingSetting.Off,
                Amount = 45,
                Lifetime = 5.5f,
                EmissionShape = CpuParticles3D.EmissionShapeEnum.Box,
                EmissionBoxExtents = new Vector3(3.2f, 3.0f, 3.2f),
                Direction = new Vector3(0.15f, -0.35f, 0.1f),
                Spread = 35f,
                InitialVelocityMin = 0.04f,
                InitialVelocityMax = 0.14f,
                Gravity = Vector3.Zero,
                ScaleAmountMin = 0.012f,
                ScaleAmountMax = 0.024f,
                Mesh = new SphereMesh { Radius = 0.5f, Height = 1.0f, RadialSegments = 5, Rings = 3 }
            };
            dust.MaterialOverride = new StandardMaterial3D
            {
                AlbedoColor = new Color(0.68f, 0.80f, 1.0f, 0.42f),
                Transparency = BaseMaterial3D.TransparencyEnum.Alpha,
                EmissionEnabled = true,
                Emission = new Color(0.55f, 0.72f, 1.0f),
                EmissionEnergyMultiplier = 1.0f
            };
            sanctum.AddChild(dust);
        }
    }

    private void ApplyAltarMaterials(Node root)
    {
        void Walk(Node n)
        {
            if (n is MeshInstance3D mi && mi.Mesh != null)
            {
                mi.SetSurfaceOverrideMaterial(0, _stoneTriplanarMat);
                if (mi.Mesh.GetSurfaceCount() > 1)
                    mi.SetSurfaceOverrideMaterial(1, _abyssalRuneMat);
            }
            foreach (Node c in n.GetChildren()) Walk(c);
        }
        Walk(root);
    }

    private void ApplyBannerMaterials(Node root)
    {
        void Walk(Node n)
        {
            if (n is MeshInstance3D mi && mi.Mesh != null)
            {
                mi.SetSurfaceOverrideMaterial(0, _bannerClothMat);
                if (mi.Mesh.GetSurfaceCount() > 1)
                    mi.SetSurfaceOverrideMaterial(1, _rustedIronMat);
            }
            foreach (Node c in n.GetChildren()) Walk(c);
        }
        Walk(root);
    }

    private static PackedScene? LoadScene(string resPath) =>
        ResourceLoader.Exists(resPath) ? GD.Load<PackedScene>(resPath) : null;

    private static Node3D? SpawnKit(Node parent, PackedScene? scene, Vector3 pos, float yawDeg)
    {
        if (scene?.Instantiate() is not Node3D inst) return null;
        inst.Position = pos;
        inst.RotationDegrees = new Vector3(0f, yawDeg, 0f);
        parent.AddChild(inst);
        return inst;
    }

    private static Node3D? SpawnWithMaterial(Node parent, PackedScene? scene, Vector3 pos, float yawDeg, Material matOverride)
    {
        var inst = SpawnKit(parent, scene, pos, yawDeg);
        if (inst == null) return null;

        void Apply(Node n)
        {
            if (n is MeshInstance3D mi) mi.MaterialOverride = matOverride;
            foreach (Node c in n.GetChildren()) Apply(c);
        }
        Apply(inst);
        return inst;
    }
}
