using Godot;

namespace AshenSpire.Game;

/// <summary>
/// Dark-medieval iron-and-parchment HUD showing vitals, posture, Shadow Legion state,
/// active Daggerfall utility magic, and contextual world prompts.
/// </summary>
public partial class DarkHudController : CanvasLayer
{
    private ProgressBar _hpBar = null!;
    private ProgressBar _staminaBar = null!;
    private ProgressBar _manaBar = null!;
    private Label _floorTitle = null!;
    private Label _magicBanner = null!;
    private Label _promptLabel = null!;
    private Label _combatLog = null!;

    public override void _Ready()
    {
        var root = new Control { AnchorRight = 1f, AnchorBottom = 1f, MouseFilter = Control.MouseFilterEnum.Ignore };
        AddChild(root);

        // Top-left Gothic Banner
        var topPanel = CreateDarkPanel(new Vector2(22, 18), new Vector2(470, 86));
        root.AddChild(topPanel);

        _floorTitle = new Label
        {
            Position = new Vector2(14, 10),
            Text = "ASHEN SPIRE — FLOOR I: THE WEEPING FEN",
            Modulate = new Color(0.88f, 0.80f, 0.64f)
        };
        _floorTitle.AddThemeFontSizeOverride("font_size", 15);
        topPanel.AddChild(_floorTitle);

        _magicBanner = new Label
        {
            Position = new Vector2(14, 38),
            Text = "SHADOW LEGION: CONCEALED  |  UTILITY: LEVITATE OFF",
            Modulate = new Color(0.68f, 0.60f, 0.94f)
        };
        _magicBanner.AddThemeFontSizeOverride("font_size", 13);
        topPanel.AddChild(_magicBanner);

        // Bottom-left Vitals Cluster
        var vitalsPanel = CreateDarkPanel(new Vector2(22, 766), new Vector2(320, 112));
        root.AddChild(vitalsPanel);

        _hpBar = CreateVitalBar(vitalsPanel, "BLOOD", new Vector2(14, 14), new Color(0.66f, 0.10f, 0.11f));
        _staminaBar = CreateVitalBar(vitalsPanel, "STAMINA", new Vector2(14, 46), new Color(0.68f, 0.52f, 0.16f));
        _manaBar = CreateVitalBar(vitalsPanel, "ABYSS", new Vector2(14, 78), new Color(0.38f, 0.22f, 0.82f));

        // Center Crosshair Pip
        var pip = new ColorRect
        {
            Size = new Vector2(4, 4),
            Position = new Vector2(798, 448),
            Color = new Color(0.85f, 0.80f, 0.70f, 0.65f),
            MouseFilter = Control.MouseFilterEnum.Ignore
        };
        root.AddChild(pip);

        // Contextual Prompt (Center-bottom)
        _promptLabel = new Label
        {
            Position = new Vector2(560, 560),
            Size = new Vector2(480, 36),
            HorizontalAlignment = HorizontalAlignment.Center,
            Modulate = new Color(0.95f, 0.85f, 0.56f),
            Text = ""
        };
        _promptLabel.AddThemeFontSizeOverride("font_size", 16);
        root.AddChild(_promptLabel);

        // Combat & Control Legend (Bottom-right)
        var legendPanel = CreateDarkPanel(new Vector2(1210, 770), new Vector2(368, 108));
        root.AddChild(legendPanel);
        _combatLog = new Label
        {
            Position = new Vector2(14, 12),
            Size = new Vector2(340, 88),
            Modulate = new Color(0.76f, 0.74f, 0.69f),
            Text = "[LMB] Strike   [RMB] Timed Parry / Block\n[Q] Levitate   [R] Conceal / Erupt Shadows\n[E] Arise (Extract)   [F] Shadow Exchange"
        };
        _combatLog.AddThemeFontSizeOverride("font_size", 13);
        legendPanel.AddChild(_combatLog);
    }

    public void UpdateState(
        float hp, float maxHp,
        float stamina, float maxStamina,
        float mana, float maxMana,
        bool isLevitating, bool shadowsConcealed, int thrallCount,
        int bladesLv, int parryLv, int shadowLv,
        string promptText)
    {
        _hpBar.MaxValue = maxHp;
        _hpBar.Value = hp;
        _staminaBar.MaxValue = maxStamina;
        _staminaBar.Value = stamina;
        _manaBar.MaxValue = maxMana;
        _manaBar.Value = mana;

        string shadowState = thrallCount == 0
            ? "NO THRALLS BOUND"
            : (shadowsConcealed ? $"CONCEALED IN SHADOW ({thrallCount})" : $"ERUPTED ({thrallCount} ACTIVE)");

        _magicBanner.Text =
            $"SHADOWS: {shadowState}  |  LEVITATE: {(isLevitating ? "ON" : "OFF")}\n" +
            $"Blades Lv.{bladesLv}  •  Parry Lv.{parryLv}  •  Shadow Mastery Lv.{shadowLv}";
        _promptLabel.Text = promptText;
    }

    private static Panel CreateDarkPanel(Vector2 pos, Vector2 size)
    {
        var panel = new Panel { Position = pos, Size = size, MouseFilter = Control.MouseFilterEnum.Ignore };
        var style = new StyleBoxFlat
        {
            BgColor = new Color(0.045f, 0.045f, 0.055f, 0.78f),
            BorderColor = new Color(0.36f, 0.31f, 0.23f, 0.85f),
            BorderWidthLeft = 2,
            BorderWidthRight = 2,
            BorderWidthTop = 2,
            BorderWidthBottom = 2,
            CornerRadiusBottomLeft = 3,
            CornerRadiusBottomRight = 3,
            CornerRadiusTopLeft = 3,
            CornerRadiusTopRight = 3
        };
        panel.AddThemeStyleboxOverride("panel", style);
        return panel;
    }

    private static ProgressBar CreateVitalBar(Panel parent, string labelText, Vector2 pos, Color fillColor)
    {
        var lbl = new Label
        {
            Position = pos,
            Text = labelText,
            Modulate = new Color(0.75f, 0.72f, 0.66f)
        };
        lbl.AddThemeFontSizeOverride("font_size", 11);
        parent.AddChild(lbl);

        var bar = new ProgressBar
        {
            Position = pos + new Vector2(68, 2),
            Size = new Vector2(220, 16),
            ShowPercentage = false
        };
        var bg = new StyleBoxFlat { BgColor = new Color(0.08f, 0.08f, 0.09f, 0.95f) };
        var fg = new StyleBoxFlat { BgColor = fillColor };
        bar.AddThemeStyleboxOverride("background", bg);
        bar.AddThemeStyleboxOverride("fill", fg);
        parent.AddChild(bar);
        return bar;
    }
}
