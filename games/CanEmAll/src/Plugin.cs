using System;
using System.Collections.Generic;
using BepInEx;
using BepInEx.Configuration;
using BepInEx.Logging;
using BepInEx.Unity.IL2CPP;
using HarmonyLib;
using Il2CppInterop.Runtime;
using Il2CppInterop.Runtime.Injection;
using UnityEngine;
using UnityEngine.InputSystem;
using EvilDragon;

namespace CanEmAllCheats;

[BepInPlugin(Guid, "EvilDragon's Cheats - Can 'Em All", Version)]
public class Plugin : BasePlugin
{
    public const string Guid = "evildragon.cheats.canemall";
    public const string Version = "2.1.0";

    internal static ManualLogSource L;
    internal static ConfigFile Cfg;
    internal static ConfigEntry<string> KeyMenu, KeyKill, KeyTeleport, KeySpawn, Theme;

    public override void Load()
    {
        L = Log;
        Cfg = Config;
        KeyMenu = Config.Bind("Hotkeys", "Menu", "F1", "Open/close menu (InputSystem key name, e.g. F1, K, Insert)");
        KeyKill = Config.Bind("Hotkeys", "KillAll", "K", "Kill all enemies");
        KeyTeleport = Config.Bind("Hotkeys", "TeleportAll", "T", "Teleport all creatures and cans");
        KeySpawn = Config.Bind("Hotkeys", "Spawn", "J", "Spawn selected creature");
        Theme = Config.Bind("Interface", "Theme", "Dragon", "Menu theme: " + string.Join(", ", Ui.ThemeNames));
        Ui.Stripped = true;   // this game strips parts of IMGUI - creating GUILayout options crashes it
        Ui.InitialTheme = Theme.Value;
        Ui.Log = m => Log.LogWarning(m);

        ClassInjector.RegisterTypeInIl2Cpp<CheatMenu>();
        var go = new GameObject("EvilDragonCheatMenu");
        GameObject.DontDestroyOnLoad(go);
        go.hideFlags = HideFlags.HideAndDontSave;
        go.AddComponent<CheatMenu>();
        new Harmony(Guid).PatchAll(typeof(Patches));
        Log.LogInfo($"EvilDragon's Cheats v{Version} loaded");
    }
}

/// Cheat settings that "Save Settings" persists to the BepInEx config file.
static class Saved
{
    static readonly Dictionary<string, ConfigEntryBase> entries = new();

    static ConfigEntry<T> E<T>(string key, T def)
    {
        if (!entries.TryGetValue(key, out var e))
        {
            e = Plugin.Cfg.Bind("Saved Settings", key, def);
            entries[key] = e;
        }
        return (ConfigEntry<T>)e;
    }

    public static T Get<T>(string key, T def) => E(key, def).Value;
    public static void Set<T>(string key, T value) => E(key, value).Value = value;
    public static void Flush() => Plugin.Cfg.Save();
}

public static class Patches
{
    [HarmonyPrefix, HarmonyPatch(typeof(Player), nameof(Player.Damage))]
    static bool PlayerDamage() => !CheatMenu.GodMode;

    [HarmonyPrefix, HarmonyPatch(typeof(Player), nameof(Player.CheckDamage))]
    static bool PlayerCheckDamage() => !CheatMenu.GodMode;

    static float savedSpeed;
    [HarmonyPrefix, HarmonyPatch(typeof(Player), nameof(Player.Move))]
    static void MovePre(Player __instance)
    {
        savedSpeed = __instance.moveSpeedMultiplier;
        __instance.moveSpeedMultiplier = savedSpeed * CheatMenu.SpeedMult;
    }
    [HarmonyPostfix, HarmonyPatch(typeof(Player), nameof(Player.Move))]
    static void MovePost(Player __instance) => __instance.moveSpeedMultiplier = savedSpeed;

    [HarmonyPrefix, HarmonyPatch(typeof(Enemy), nameof(Enemy.Damage))]
    static void EnemyDamage(ref float damage)
    {
        if (CheatMenu.OneHit) damage = 999999f;
    }

    // HUD: show ∞ instead of the ammo count while infinite ammo is on
    [HarmonyPostfix, HarmonyPatch(typeof(BulletCounter), nameof(BulletCounter.UpdateBulletCount))]
    static void BulletCountPost(BulletCounter __instance) => CheatMenu.ApplyInfinity(__instance);

    [HarmonyPostfix, HarmonyPatch(typeof(BulletCounter), nameof(BulletCounter.UpdateFuelCount))]
    static void FuelCountPost(BulletCounter __instance) => CheatMenu.ApplyInfinity(__instance);

    // casino: every spin wins, optionally always the prize with the biggest multiplier
    static float baseWin = -1f, baseNearMiss = -1f;
    [HarmonyPrefix, HarmonyPatch(typeof(SlotMachine), nameof(SlotMachine.GenerateResult))]
    static void SlotOdds(SlotMachine __instance)
    {
        if (baseWin < 0f) { baseWin = __instance.winChance; baseNearMiss = __instance.nearMissChance; }
        bool win = CheatMenu.SlotWin || CheatMenu.SlotJackpot;
        __instance.winChance = win ? 1f : baseWin;
        __instance.nearMissChance = win ? 0f : baseNearMiss;
    }

    [HarmonyPostfix, HarmonyPatch(typeof(SlotMachine), nameof(SlotMachine.GetRandomPrize))]
    static void SlotPrize(SlotMachine __instance, ref int __result)
    {
        if (!CheatMenu.SlotJackpot || __instance.prizes == null) return;
        int best = __result;
        float top = float.MinValue;
        for (int i = 0; i < __instance.prizes.Length; i++)
        {
            var pr = __instance.prizes[i];
            if (pr != null && pr.multiplier > top) { top = pr.multiplier; best = i; }
        }
        __result = best;
    }

    [HarmonyPrefix, HarmonyPatch(typeof(MoneyManager), nameof(MoneyManager.AddMoney))]
    static void AddMoneyPre(ref int amount)
    {
        if (CheatMenu.MoneyMult > 1 && amount > 0)
            amount = (int)Math.Min((long)amount * CheatMenu.MoneyMult, int.MaxValue);
    }
}


public class CheatMenu : MonoBehaviour
{
    public CheatMenu(IntPtr ptr) : base(ptr) { }

    public static bool GodMode, OneHit, InfAmmo, SlotWin, SlotJackpot;
    public static float SpeedMult = 1f;
    public static int MoneyMult = 1;

    bool show;
    int tab;
    string lastGuiError;
    static readonly string[] Tabs = { "Player", "Money", "Factory", "Spawn", "Settings" };

    // ---------------- saved settings ----------------
    bool settingsLoaded;

    void LoadSettings()
    {
        settingsLoaded = true;
        try
        {
            GodMode = Saved.Get("GodMode", false);
            OneHit = Saved.Get("OneHit", false);
            InfAmmo = Saved.Get("InfiniteAmmo", false);
            autoKill = Saved.Get("AutoKill", false);
            infStamina = Saved.Get("InfiniteStamina", false);
            SpeedMult = Saved.Get("WalkSpeed", 1f);
            MoneyMult = Saved.Get("IncomeMultiplier", 1);
            turbo = Saved.Get("TurboMachines", false);
            fastConveyor = Saved.Get("FastConveyor", false);
            allShiny = Saved.Get("AllShiny", false);
            turretAmmo = Saved.Get("TurretInfiniteAmmo", false);
            cansPerEnemyBonus = Saved.Get("ExtraCansPerEnemy", 0);
            atCrosshair = Saved.Get("SpawnAtCrosshair", true);
            tpToCrosshair = Saved.Get("TeleportToCrosshair", true);
            spawnCount = Saved.Get("SpawnCount", 1L);
            canCount = Saved.Get("CanCount", 5L);
            canValue = Saved.Get("CanValue", 1000L);
            SlotWin = Saved.Get("CasinoAlwaysWin", false);
            SlotJackpot = Saved.Get("CasinoAlwaysJackpot", false);
        }
        catch (Exception e) { Plugin.L.LogWarning("Load settings: " + e.Message); }
    }

    void SaveSettings()
    {
        try
        {
            Saved.Set("GodMode", GodMode);
            Saved.Set("OneHit", OneHit);
            Saved.Set("InfiniteAmmo", InfAmmo);
            Saved.Set("AutoKill", autoKill);
            Saved.Set("InfiniteStamina", infStamina);
            Saved.Set("WalkSpeed", SpeedMult);
            Saved.Set("IncomeMultiplier", MoneyMult);
            Saved.Set("TurboMachines", turbo);
            Saved.Set("FastConveyor", fastConveyor);
            Saved.Set("AllShiny", allShiny);
            Saved.Set("TurretInfiniteAmmo", turretAmmo);
            Saved.Set("ExtraCansPerEnemy", cansPerEnemyBonus);
            Saved.Set("SpawnAtCrosshair", atCrosshair);
            Saved.Set("TeleportToCrosshair", tpToCrosshair);
            Saved.Set("SpawnCount", spawnCount);
            Saved.Set("CanCount", canCount);
            Saved.Set("CanValue", canValue);
            Saved.Set("CasinoAlwaysWin", SlotWin);
            Saved.Set("CasinoAlwaysJackpot", SlotJackpot);
            Saved.Flush();
            SetStatus("Settings saved - they load automatically next time");
        }
        catch (Exception e) { Plugin.L.LogError(e); SetStatus("Could not save settings - see log"); }
    }

    // player
    bool infStamina, freezeTimer, autoKill;
    float ammoTick, autoKillTick, frozenTime = -1f, timeScale = 1f;

    // money
    long moneyAmount = 1_000_000;

    // factory
    bool turbo, turretAmmo, allShiny, fastConveyor;
    int cansPerEnemyBonus;
    float origInterval = -1f, origConveyor = -1f, origShiny = -1f;
    int origProcMult = -1, origCansPerEnemy = -1;

    // spawning
    int enemyIdx;
    long spawnCount = 1, canCount = 5, canValue = 1000;
    bool spawnShiny, canShiny, atCrosshair = true;
    string status = "";
    float statusTime;

    // number input (TextField is stripped in this game, so we read the keyboard ourselves)
    string editId, editBuf = "";
    long editMin, editMax;
    Action<long> editSet;

    // key rebinding
    ConfigEntry<string> rebinding;

    // teleport
    bool tpToCrosshair = true;
    Rect menuRect;

    static readonly long[] CountPresets = { 1, 5, 10, 25, 50, 100 };
    static readonly long[] CanCountPresets = { 1, 5, 10, 25, 50, 100 };
    static readonly long[] CanValuePresets = { 100, 1_000, 10_000, 100_000, 1_000_000, 10_000_000 };
    static readonly long[] MoneyPresets = { 10_000, 100_000, 1_000_000, 10_000_000, 100_000_000, 1_000_000_000 };
    static readonly int[] MultPresets = { 1, 2, 5, 10, 50, 100 };

    void SetStatus(string s) { status = s; statusTime = Time.unscaledTime; Plugin.L.LogInfo(s); }

    static string Short(long v) =>
        v >= 1_000_000_000 ? $"{v / 1_000_000_000d:0.#}B" :
        v >= 1_000_000 ? $"{v / 1_000_000d:0.#}M" :
        v >= 1_000 ? $"{v / 1_000d:0.#}K" : v.ToString();

    static string Nice(string n)
    {
        if (string.IsNullOrEmpty(n)) return "?";
        n = n.Replace("(Clone)", "").Replace("_", " ").Trim();
        // strip leading sort index like "1 Dragon Spark"
        int sp = n.IndexOf(' ');
        if (sp > 0 && int.TryParse(n.Substring(0, sp), out _)) n = n.Substring(sp + 1);
        return n;
    }

    // ---------------- HUD infinity ----------------
    static string infGlyph;
    public static void ApplyInfinity(BulletCounter bc)
    {
        if (!InfAmmo || bc == null) return;
        try
        {
            var t = bc.text;
            if (t == null) return;
            if (infGlyph == null)
            {
                infGlyph = "∞";
                try { if (t.font != null && !t.font.HasCharacter('∞', true, true)) infGlyph = "<b>oo</b>"; } catch { }
            }
            t.text = infGlyph;
        }
        catch { }
    }

    static void RefillAllWeapons()
    {
        try
        {
            var inv = Inventory.Instance;
            if (inv == null || inv.allWeapons == null) return;
            foreach (var w in inv.allWeapons)
                if (w != null) RefillWeapon(w);
        }
        catch { }
    }

    static void RefillWeapon(Weapon w)
    {
        var pistol = w.TryCast<Pistol>();
        if (pistol != null) { if (pistol.bulletCount < pistol.maxBulletCount) pistol.bulletCount = pistol.maxBulletCount; return; }
        var ak = w.TryCast<AK47>();
        if (ak != null) { if (ak.bulletCount < ak.maxBulletCount) ak.bulletCount = ak.maxBulletCount; return; }
        var smg = w.TryCast<SMG>();
        if (smg != null) { if (smg.bulletCount < smg.maxBulletCount) smg.bulletCount = smg.maxBulletCount; return; }
        var shotgun = w.TryCast<Shotgun>();
        if (shotgun != null) { if (shotgun.bulletCount < shotgun.maxBulletCount) shotgun.bulletCount = shotgun.maxBulletCount; return; }
        var rocket = w.TryCast<RocketLauncher>();
        if (rocket != null) { if (rocket.bulletCount < rocket.maxBulletCount) rocket.bulletCount = rocket.maxBulletCount; return; }
        var flame = w.TryCast<FlameThrower>();
        if (flame != null) { if (flame.fuel < flame.maxFuel) flame.fuel = flame.maxFuel; return; }
        var saw = w.TryCast<Chainsaw>();
        if (saw != null) { if (saw.fuel < saw.maxFuel) saw.fuel = saw.maxFuel; }
    }

    static void RefreshAmmoHud()
    {
        try
        {
            var inv = Inventory.Instance;
            if (inv == null || inv.allWeapons == null || inv.allWeapons.Count == 0) return;
            var w = inv.allWeapons[Mathf.Clamp(inv.currentWeaponIndex, 0, inv.allWeapons.Count - 1)];
            if (w != null && w.gameObject.activeInHierarchy) w.Select();
        }
        catch { }
    }

    // ---------------- keyboard ----------------
    static Key ParseKey(string s) => Enum.TryParse<Key>(s, true, out var k) ? k : Key.None;

    static bool Pressed(Keyboard kb, Key k)
    {
        if (k == Key.None) return false;
        try { return kb[k].wasPressedThisFrame; } catch { return false; }
    }

    static readonly Key[] DigitKeys =
    {
        Key.Digit0, Key.Digit1, Key.Digit2, Key.Digit3, Key.Digit4, Key.Digit5, Key.Digit6, Key.Digit7, Key.Digit8, Key.Digit9,
    };
    static readonly Key[] NumpadKeys =
    {
        Key.Numpad0, Key.Numpad1, Key.Numpad2, Key.Numpad3, Key.Numpad4, Key.Numpad5, Key.Numpad6, Key.Numpad7, Key.Numpad8, Key.Numpad9,
    };
    static Key[] allKeys;

    void HandleNumberInput(Keyboard kb)
    {
        for (int d = 0; d <= 9; d++)
            if ((Pressed(kb, DigitKeys[d]) || Pressed(kb, NumpadKeys[d])) && editBuf.Length < 13)
                editBuf += (char)('0' + d);
        if (Pressed(kb, Key.Backspace) && editBuf.Length > 0) editBuf = editBuf.Substring(0, editBuf.Length - 1);
        if (Pressed(kb, Key.Delete)) editBuf = "";

        if (editBuf.Length > 0 && long.TryParse(editBuf, out var v))
            editSet?.Invoke(Math.Clamp(v, editMin, editMax));

        if (Pressed(kb, Key.Enter) || Pressed(kb, Key.NumpadEnter) || Pressed(kb, Key.Escape)) editId = null;
    }

    void HandleRebind(Keyboard kb)
    {
        if (Pressed(kb, Key.Escape)) { rebinding = null; SetStatus("Cancelled"); return; }
        allKeys ??= (Key[])Enum.GetValues(typeof(Key));
        foreach (var k in allKeys)
        {
            if (k == Key.None || k == Key.Escape) continue;
            if (Pressed(kb, k))
            {
                rebinding.Value = k.ToString();
                SetStatus($"{rebinding.Definition.Key} → {k}");
                rebinding = null;
                return;
            }
        }
    }

    // ---------------- update ----------------
    void Update()
    {
        if (!settingsLoaded) LoadSettings();
        var kb = Keyboard.current;
        if (kb != null)
        {
            if (rebinding != null) HandleRebind(kb);
            else if (editId != null) HandleNumberInput(kb);
            else
            {
                if (Pressed(kb, ParseKey(Plugin.KeyMenu.Value))) show = !show;
                if (Pressed(kb, ParseKey(Plugin.KeyKill.Value))) KillAllEnemies();
                if (Pressed(kb, ParseKey(Plugin.KeyTeleport.Value))) TeleportToMe(true, true, null);
                if (Pressed(kb, ParseKey(Plugin.KeySpawn.Value))) SpawnSelected();
            }
        }
        if (!show) { editId = null; rebinding = null; }
        if (show != inputBlocked) SetGameInput(!show);

        try { Tick(); } catch (Exception e) { Plugin.L.LogError(e); }
    }

    // While the menu is open, the game must not react to clicks/mouse (no shooting, no camera turning).
    bool inputBlocked;
    void SetGameInput(bool enabled)
    {
        inputBlocked = !enabled;
        try
        {
            var pi = Player.Instance != null ? Player.Instance.playerInput : null;
            if (pi == null) return;
            if (enabled) pi.ActivateInput(); else pi.DeactivateInput();
        }
        catch (Exception e) { Plugin.L.LogWarning("Input toggle: " + e.Message); }
    }

    void Tick()
    {
        var p = Player.Instance;
        if (p != null && infStamina) { p.infiniteStamina = true; p.currentStamina = p.maxStamina; }

        // Refill ammo fields directly every frame. (Calling Weapon.RestoreAmmo() made the
        // rocket launcher restart its reload animation over and over.)
        if (InfAmmo) RefillAllWeapons();

        ammoTick -= Time.unscaledDeltaTime;
        if (ammoTick <= 0f)
        {
            ammoTick = 0.25f;
            if (InfAmmo && BulletCounter.Instance != null) ApplyInfinity(BulletCounter.Instance);
            if (turretAmmo && GameManager.Instance != null) GameManager.Instance.RestoreTurretAmmo();
        }

        if (autoKill)
        {
            autoKillTick -= Time.unscaledDeltaTime;
            if (autoKillTick <= 0f) { autoKillTick = 1f; KillAllEnemies(silent: true); }
        }

        var gm = GameManager.Instance;
        if (gm == null) return;

        if (freezeTimer) { if (frozenTime < 0f) frozenTime = gm.Timer; gm._Timer_k__BackingField = frozenTime; }
        else frozenTime = -1f;

        if (turbo)
        {
            if (origInterval < 0f) { origInterval = gm.processInterval; origProcMult = gm.processSpeedMultiplier; }
            gm.processInterval = 0.01f;
            gm.processSpeedMultiplier = Math.Max(origProcMult, 1) * 20;
        }
        else if (origInterval >= 0f) { gm.processInterval = origInterval; gm.processSpeedMultiplier = origProcMult; origInterval = -1f; }

        if (fastConveyor)
        {
            if (origConveyor < 0f) origConveyor = gm.conveyorSpeed;
            if (gm.conveyorSpeed != origConveyor * 4f) { gm.conveyorSpeed = origConveyor * 4f; gm.UpdateConveyorSpeed(); }
        }
        else if (origConveyor >= 0f) { gm.conveyorSpeed = origConveyor; gm.UpdateConveyorSpeed(); origConveyor = -1f; }

        if (allShiny) { if (origShiny < 0f) origShiny = gm.shinyCanProbability; gm.shinyCanProbability = 1f; }
        else if (origShiny >= 0f) { gm.shinyCanProbability = origShiny; origShiny = -1f; }

        if (cansPerEnemyBonus > 0)
        {
            if (origCansPerEnemy < 0) origCansPerEnemy = gm.cansPerEnemy;
            gm.cansPerEnemy = origCansPerEnemy + cansPerEnemyBonus;
        }
        else if (origCansPerEnemy >= 0) { gm.cansPerEnemy = origCansPerEnemy; origCansPerEnemy = -1; }

        if (!gm.IsPaused && timeScale != 1f && Time.timeScale != timeScale) Time.timeScale = timeScale;
    }

    void LateUpdate()
    {
        if (show) { Cursor.lockState = CursorLockMode.None; Cursor.visible = true; }
    }

    // ---------------- GUI ----------------
    void OnGUI()
    {
        if (!show) return;
        Ui.Init();
        bool areaOpen = false;
        try
        {
            var rect = new Rect(24, 24, 460, Screen.height - 48);
            menuRect = rect;
            if (Ui.Styled) GUILayout.BeginArea(rect, Ui.Panel); else GUILayout.BeginArea(rect, GUI.skin.box);
            areaOpen = true;
            Draw();
            GUILayout.EndArea();
            areaOpen = false;
        }
        catch (Exception e)
        {
            var msg = e.ToString();
            if (msg != lastGuiError) { lastGuiError = msg; Plugin.L.LogError(e); }
            if (areaOpen) try { GUILayout.EndArea(); } catch { }
        }
    }

    void Draw()
    {
        GUILayout.BeginHorizontal();
        if (Ui.Styled && Ui.Logo != null && Ui.Logo.normal.background != null) Ui.Label("", Ui.Logo);
        GUILayout.BeginVertical();
        Ui.Label($"EvilDragon's <color={Ui.BHex}>Cheats</color>", Ui.Title);
        Ui.Label($"Can 'Em All  ·  v{Plugin.Version}", Ui.Sub);
        GUILayout.EndVertical();
        GUILayout.EndHorizontal();
        Ui.Space(6);
        GUILayout.BeginHorizontal();
        Ui.KeyHint(Plugin.KeyKill.Value, "Kill all");
        Ui.KeyHint(Plugin.KeyTeleport.Value, "Teleport all");
        GUILayout.EndHorizontal();
        GUILayout.BeginHorizontal();
        Ui.KeyHint(Plugin.KeySpawn.Value, "Spawn");
        Ui.KeyHint(Plugin.KeyMenu.Value, "Menu");
        GUILayout.EndHorizontal();
        Ui.Space(6);

        GUILayout.BeginHorizontal();
        for (int i = 0; i < Tabs.Length; i++)
            if (Ui.Button(Tabs[i], i == tab ? Ui.TabOn : Ui.Tab)) { tab = i; editId = null; rebinding = null; }
        GUILayout.EndHorizontal();
        Ui.Space(4);

        switch (tab)
        {
            case 0: DrawPlayer(); break;
            case 1: DrawMoney(); break;
            case 2: DrawFactory(); break;
            case 3: DrawSpawn(); break;
            case 4: DrawSettings(); break;
        }

        if (status.Length > 0 && Time.unscaledTime - statusTime < 6f)
        {
            Ui.Space(8);
            Ui.Label("» " + status, Ui.Status);
        }
    }

    /// Clickable number field. Click it, type digits, Enter to confirm.
    long NumField(string id, string label, long value, long min, long max, Action<long> set)
    {
        bool editing = editId == id;
        GUILayout.BeginHorizontal();
        Ui.Label(label, Ui.Sub, Ui.W(110));
        string shown = editing ? (editBuf.Length == 0 ? "_" : editBuf + "_") + $"   <size=12><color={Ui.AHex}>Enter = OK</color></size>" : value.ToString("N0") + "   <size=12><color=#b8c2d6>click to type</color></size>";
        if (Ui.Button(shown, editing ? Ui.FieldOn : Ui.Field))
        {
            if (editing) editId = null;
            else { editId = id; editBuf = ""; editMin = min; editMax = max; editSet = set; }
        }
        GUILayout.EndHorizontal();
        return value;
    }

    void DrawPlayer()
    {
        Ui.Header("Combat");
        GodMode = Ui.Toggle(GodMode, "God Mode", "no damage");
        OneHit = Ui.Toggle(OneHit, "One-Hit Kill");
        bool ia = Ui.Toggle(InfAmmo, InfAmmo ? "Infinite Ammo  ∞" : "Infinite Ammo");
        if (ia != InfAmmo) { InfAmmo = ia; if (InfAmmo && BulletCounter.Instance != null) ApplyInfinity(BulletCounter.Instance); else RefreshAmmoHud(); }
        autoKill = Ui.Toggle(autoKill, "Auto Kill", "kills everything every second");

        Ui.Header("Movement");
        bool st = Ui.Toggle(infStamina, "Infinite Stamina");
        if (st != infStamina)
        {
            infStamina = st;
            if (!st && Player.Instance != null) Player.Instance.infiniteStamina = Player.Instance.defaultInfiniteStamina;
        }
        SpeedMult = Ui.Stepper("Walk Speed", SpeedMult, 0.5f, 1f, 10f);

        Ui.Header("Time");
        freezeTimer = Ui.Toggle(freezeTimer, "Freeze Day Timer");
        float ts = Ui.Stepper("Game Speed", timeScale, 0.25f, 0.25f, 5f, "0.00");
        if (ts != timeScale) { timeScale = ts; Time.timeScale = ts; }

        Ui.Header("Actions");
        GUILayout.BeginHorizontal();
        if (Ui.Button($"Kill All  [{Plugin.KeyKill.Value}]", Ui.Danger)) KillAllEnemies();
        if (Ui.Button("Save Settings", Ui.Tab)) SaveSettings();
        GUILayout.EndHorizontal();
    }

    void DrawMoney()
    {
        var mm = MoneyManager.Instance;
        Ui.Header("Balance");
        Ui.Label($"<size=22><b>$ {(mm != null ? mm.Money.ToString("N0") : "-")}</b></size>", Ui.Text);

        Ui.Header("Amount");
        moneyAmount = Ui.Chips(moneyAmount, MoneyPresets, v => Short(v), 6);
        NumField("money", "Custom amount", moneyAmount, 1, 1_000_000_000_000_000L, v => moneyAmount = v);
        GUILayout.BeginHorizontal();
        if (Ui.Button($"+ {Short(moneyAmount)}", Ui.Primary)) AddMoney(moneyAmount);
        if (Ui.Button($"− {Short(moneyAmount)}", Ui.Tab)) AddMoney(-moneyAmount);
        if (Ui.Button("= Set", Ui.Tab) && mm != null) { mm.SetMoney(moneyAmount); SetStatus($"Money set to {moneyAmount:N0}"); }
        GUILayout.EndHorizontal();

        Ui.Header("Income Multiplier");
        MoneyMult = Ui.Chips(MoneyMult, MultPresets, v => "x" + v, 6);

        Ui.Header("Casino");
        bool casinoOpen = false;
        try { casinoOpen = MailManager.Instance != null && MailManager.Instance.HasAccepted(MailId.FeelingLucky); } catch { }
        if (casinoOpen) Ui.Label("Slot machine unlocked", Ui.Text);
        else if (Ui.Button("Unlock Casino now", Ui.Primary)) UnlockCasino();
        SlotWin = Ui.Toggle(SlotWin, "Always Win", "every slot machine spin wins");
        SlotJackpot = Ui.Toggle(SlotJackpot, "Always Jackpot", "every spin lands on the biggest prize");

        Ui.Header("Rebirth Points");
        var sd = SaveManager.Instance != null ? SaveManager.Instance.CurrentSaveData : null;
        GUILayout.BeginHorizontal();
        Ui.Label($"<b>{(sd != null ? sd.upgradePoints.ToString() : "-")}</b> points", Ui.Text, Ui.W(120));
        if (Ui.Button("+1", Ui.Chip)) AddPoints(1);
        if (Ui.Button("+10", Ui.Chip)) AddPoints(10);
        if (Ui.Button("+100", Ui.Chip)) AddPoints(100);
        GUILayout.EndHorizontal();
    }

    void DrawFactory()
    {
        var gm = GameManager.Instance;
        if (gm == null) { Ui.Label("Load into a game first.", Ui.Text); return; }

        Ui.Header("Processing");
        turbo = Ui.Toggle(turbo, "Turbo Machines", "20x faster");
        fastConveyor = Ui.Toggle(fastConveyor, "Conveyor x4");
        allShiny = Ui.Toggle(allShiny, "All Cans Shiny");
        Ui.Label($"Interval {gm.processInterval:0.00}s  ·  Speed x{gm.processSpeedMultiplier}  ·  {gm.cansPerEnemy} cans/enemy", Ui.Sub);

        Ui.Header("Extra Cans per Enemy");
        cansPerEnemyBonus = Ui.Chips(cansPerEnemyBonus, new[] { 0, 1, 2, 5, 10, 25 }, v => v == 0 ? "Off" : "+" + v, 6);

        Ui.Header("Defense");
        turretAmmo = Ui.Toggle(turretAmmo, "Turrets Infinite Ammo");

        Ui.Header("Actions");
        if (Ui.Button("Turn On All Machines, Turrets & Robots", Ui.Tab))
        {
            try { gm.TurnOnMachines(true); gm.TurnOnTurrets(); gm.TurnOnRobotCleaner(); SetStatus("Machines, turrets and robots on"); }
            catch (Exception e) { Plugin.L.LogError(e); SetStatus("Error - see log"); }
        }
        if (Ui.Button("Unlock All Skills", Ui.Primary)) UnlockAllSkills();
    }

    void DrawSpawn()
    {
        var truck = Truck.Instance;
        bool haveEnemies = truck != null && truck.allEnemyPrefabs != null && truck.allEnemyPrefabs.Count > 0;

        Ui.Header("Spawn Location");
        atCrosshair = Ui.Chips(atCrosshair, new[] { true, false }, v => v ? "At Crosshair" : "In Front of Me", 2);

        Ui.Header("Creature");
        Enemy prefab = null;
        if (!haveEnemies) Ui.Label("Load into a game first.", Ui.Text);
        else
        {
            int n = truck.allEnemyPrefabs.Count;
            enemyIdx = Mathf.Clamp(enemyIdx, 0, n - 1);
            var idx = new int[n];
            for (int i = 0; i < n; i++) idx[i] = i;
            enemyIdx = Ui.Chips(enemyIdx, idx, i => Nice(truck.allEnemyPrefabs[i] != null ? truck.allEnemyPrefabs[i].name : null), 3);
            prefab = truck.allEnemyPrefabs[enemyIdx];

            spawnCount = Ui.Chips(spawnCount, CountPresets, v => v.ToString(), 6);
            NumField("spawnCount", "Custom count", spawnCount, 1, 1000, v => spawnCount = v);
            spawnShiny = Ui.Toggle(spawnShiny, "Shiny Variant");
            if (Ui.Button($"SPAWN {spawnCount}x {Nice(prefab != null ? prefab.name : null)}  [{Plugin.KeySpawn.Value}]", Ui.Primary)) SpawnSelected();
        }

        Ui.Header("Cans");
        canValue = Ui.Chips(canValue, CanValuePresets, v => "$" + Short(v), 6);
        NumField("canValue", "Custom value", canValue, 1, int.MaxValue, v => canValue = v);
        canCount = Ui.Chips(canCount, CanCountPresets, v => v.ToString(), 6);
        NumField("canCount", "Custom count", canCount, 1, 1000, v => canCount = v);
        canShiny = Ui.Toggle(canShiny, "Shiny Cans");
        if (Ui.Button($"SPAWN {canCount}x CAN  (${Short(canValue)})", Ui.Primary)) SpawnCans();

        Ui.Header("Teleport");
        tpToCrosshair = Ui.Chips(tpToCrosshair, new[] { true, false }, v => v ? "To Crosshair / Mouse" : "To Me", 2);
        GUILayout.BeginHorizontal();
        if (Ui.Button("All Creatures", Ui.Tab)) TeleportToMe(true, false, null);
        if (prefab != null && Ui.Button("Only " + Nice(prefab.name), Ui.Tab)) TeleportToMe(true, false, Nice(prefab.name));
        GUILayout.EndHorizontal();
        GUILayout.BeginHorizontal();
        if (Ui.Button("All Cans", Ui.Tab)) TeleportToMe(false, true, null);
        if (Ui.Button($"Everything  [{Plugin.KeyTeleport.Value}]", Ui.Primary)) TeleportToMe(true, true, null);
        GUILayout.EndHorizontal();

        Ui.Space(4);
        if (Ui.Button($"Kill All  [{Plugin.KeyKill.Value}]", Ui.Danger)) KillAllEnemies();
    }

    void DrawSettings()
    {
        Ui.Header("Theme");
        string th = Ui.Chips(Ui.CurrentTheme, Ui.ThemeNames, n => n, 3);
        if (th != Ui.CurrentTheme)
        {
            Ui.SetTheme(th);
            Plugin.Theme.Value = th;
            SetStatus($"Theme: {th}");
        }

        DrawKeys();

        Ui.Header("Settings");
        Ui.Label("Saves all toggles and values so they are active the next time you start the game.", Ui.Sub);
        if (Ui.Button("Save Settings", Ui.Primary)) SaveSettings();
    }

    void DrawKeys()
    {
        Ui.Header("Keybinds");
        Ui.Label("Click a key, then press the new key (Esc = cancel).", Ui.Sub);
        KeyRow("Open menu", Plugin.KeyMenu);
        KeyRow("Kill all enemies", Plugin.KeyKill);
        KeyRow("Teleport everything", Plugin.KeyTeleport);
        KeyRow("Spawn selected creature", Plugin.KeySpawn);
        Ui.Space(6);
        Ui.Label($"Saved in BepInEx\\config\\{Plugin.Guid}.cfg", Ui.Sub);
    }

    void KeyRow(string label, ConfigEntry<string> entry)
    {
        bool active = rebinding == entry;
        GUILayout.BeginHorizontal();
        Ui.Label(label, Ui.Text, Ui.W(220));
        if (Ui.Button(active ? "Press a key…" : entry.Value, active ? Ui.FieldOn : Ui.Chip))
            rebinding = active ? null : entry;
        GUILayout.EndHorizontal();
    }

    // ---------------- actions ----------------
    Vector3 SpawnPoint(int i, int count, float baseDist, float spacing = 1.1f)
    {
        var p = Player.Instance;
        var cam = Camera.main;
        var origin = p != null ? p.transform.position : Vector3.zero;
        var fwd = cam != null ? cam.transform.forward : Vector3.forward;

        Vector3 center;
        RaycastHit hit;
        if (atCrosshair && cam != null && Physics.Raycast(cam.transform.position, cam.transform.forward, out hit, 80f))
            center = hit.point - cam.transform.forward * 0.6f + Vector3.up * 0.4f;
        else
        {
            var f = fwd; f.y = 0; if (f.sqrMagnitude < 0.01f) f = Vector3.forward; f.Normalize();
            center = origin + f * baseDist + Vector3.up * 0.5f;
        }
        return center + GridOffset(i, count, fwd, spacing);
    }

    static Vector3 GridOffset(int i, int count, Vector3 fwd, float spacing)
    {
        var flat = fwd; flat.y = 0; if (flat.sqrMagnitude < 0.01f) flat = Vector3.forward; flat.Normalize();
        var right = Vector3.Cross(Vector3.up, flat);
        int perRow = Math.Max(1, (int)Math.Ceiling(Math.Sqrt(count)));
        float x = (i % perRow - (perRow - 1) / 2f) * spacing;
        float z = (i / perRow) * spacing;
        return right * x + flat * z;
    }

    static Weapon CurrentWeapon()
    {
        try
        {
            var inv = Inventory.Instance;
            if (inv == null || inv.allWeapons == null || inv.allWeapons.Count == 0) return null;
            return inv.allWeapons[Mathf.Clamp(inv.currentWeaponIndex, 0, inv.allWeapons.Count - 1)];
        }
        catch { return null; }
    }

    static List<T> FindAll<T>() where T : Component
    {
        var list = new List<T>();
        try
        {
            var found = UnityEngine.Object.FindObjectsByType(Il2CppType.Of<T>(), FindObjectsSortMode.None);
            foreach (var o in found)
            {
                var c = o.TryCast<T>();
                if (c != null) list.Add(c);
            }
        }
        catch (Exception ex) { Plugin.L.LogWarning($"FindObjectsByType<{typeof(T).Name}> failed: " + ex.Message); }
        return list;
    }

    static List<Enemy> AllEnemies()
    {
        var list = FindAll<Enemy>();
        var seen = new HashSet<IntPtr>();
        foreach (var e in list) seen.Add(e.Pointer);
        try
        {
            var gm = GameManager.Instance;
            if (gm != null && gm.enemies != null)
                foreach (var e in gm.enemies)
                    if (e != null && seen.Add(e.Pointer)) list.Add(e);
        }
        catch { }
        return list;
    }

    void KillAllEnemies(bool silent = false)
    {
        int killed = 0, total = 0;
        var weapon = CurrentWeapon();
        foreach (var e in AllEnemies())
        {
            try
            {
                if (e == null || !e.gameObject.activeInHierarchy || e.IsDead) continue;
                total++;
                var pos = e.transform.position;
                e.Damage(999999f, Vector3.up, pos, 1f, true, false, weapon, false, true, 1f);
                if (!e.IsDead) { e.health = 0f; e.Damage(1f, Vector3.up, pos, 1f, false, false, weapon, false, false, 1f); }
                if (e.IsDead) killed++;
            }
            catch (Exception ex) { Plugin.L.LogError(ex); }
        }
        if (!silent || killed > 0)
            SetStatus(total == 0 ? "No living enemies found" : $"Killed {killed}/{total} enemies");
    }

    /// Where teleported things land: at the crosshair (or mouse when the menu is open) or right in front of the player.
    Vector3 TeleportTarget(out Vector3 flat)
    {
        var p = Player.Instance;
        var cam = Camera.main;
        var fwd = cam != null ? cam.transform.forward : p.transform.forward;
        flat = fwd; flat.y = 0; if (flat.sqrMagnitude < 0.01f) flat = Vector3.forward; flat.Normalize();

        if (tpToCrosshair && cam != null)
        {
            Ray ray = new Ray(cam.transform.position, cam.transform.forward);
            try
            {
                var mouse = Mouse.current;
                if (show && mouse != null)
                {
                    var mp = mouse.position.ReadValue();
                    var guiPoint = new Vector2(mp.x, Screen.height - mp.y);
                    if (!menuRect.Contains(guiPoint)) ray = cam.ScreenPointToRay(new Vector3(mp.x, mp.y, 0));
                }
            }
            catch { }
            if (Physics.Raycast(ray, out RaycastHit hit, 120f))
                return hit.point + hit.normal * 0.6f + Vector3.up * 0.4f;
            return ray.origin + ray.direction * 10f;
        }
        return p.transform.position + flat * 2.5f + Vector3.up * 0.8f;
    }

    static Vector3 Jitter(float r) => new(UnityEngine.Random.Range(-r, r), UnityEngine.Random.Range(0f, r), UnityEngine.Random.Range(-r, r));

    void TeleportToMe(bool enemies, bool cans, string onlyType)
    {
        var p = Player.Instance;
        if (p == null) { SetStatus("No player found"); return; }
        var target = TeleportTarget(out var flat);

        int ne = 0, nc = 0;
        if (enemies)
        {
            var list = new List<Enemy>();
            foreach (var e in AllEnemies())
            {
                try
                {
                    if (e == null || !e.gameObject.activeInHierarchy || e.isHeld) continue;
                    if (onlyType != null && Nice(e.name) != onlyType) continue;
                    list.Add(e);
                }
                catch { }
            }
            for (int i = 0; i < list.Count; i++)
            {
                try
                {
                    var pos = target + Jitter(0.35f) + Vector3.up * (i * 0.05f);
                    Place(list[i], pos, Quaternion.LookRotation(-flat));
                    if (!list[i].IsDead) try { list[i].ClearCurrentPath(); } catch { }
                    ne++;
                }
                catch (Exception ex) { Plugin.L.LogError(ex); }
            }
        }
        if (cans)
        {
            var list = new List<Can>();
            foreach (var c in FindAll<Can>())
            {
                try
                {
                    if (c == null || !c.gameObject.activeInHierarchy || c.IsInPool || c.isHeld) continue;
                    list.Add(c);
                }
                catch { }
            }
            for (int i = 0; i < list.Count; i++)
            {
                try
                {
                    var pos = target + Jitter(0.25f) + Vector3.up * (0.3f + i * 0.03f);
                    var c = list[i];
                    c.transform.position = pos;
                    if (c.rb != null) { c.rb.position = pos; if (!c.rb.isKinematic) { c.rb.linearVelocity = Vector3.zero; c.rb.angularVelocity = Vector3.zero; } }
                    nc++;
                }
                catch (Exception ex) { Plugin.L.LogError(ex); }
            }
        }

        var parts = new List<string>();
        if (enemies) parts.Add($"{ne} creature(s)");
        if (cans) parts.Add($"{nc} can(s)");
        SetStatus(string.Join(" + ", parts) + (tpToCrosshair ? " teleported to crosshair" : " teleported to you"));
    }

    void SpawnSelected()
    {
        var truck = Truck.Instance;
        if (truck == null || truck.allEnemyPrefabs == null || truck.allEnemyPrefabs.Count == 0) { SetStatus("Load into a game first"); return; }
        enemyIdx = Mathf.Clamp(enemyIdx, 0, truck.allEnemyPrefabs.Count - 1);
        SpawnEnemies(truck, truck.allEnemyPrefabs[enemyIdx]);
    }

    void SpawnEnemies(Truck truck, Enemy prefab)
    {
        if (prefab == null) return;
        int ok = 0, count = (int)spawnCount;
        float radius = truck.roamRadius > 0 ? truck.roamRadius : 10f;
        for (int i = 0; i < count; i++)
        {
            try
            {
                var pos = SpawnPoint(i, count, 4f);
                var rot = Quaternion.Euler(0, UnityEngine.Random.Range(0f, 360f), 0);
                Enemy e = null;
                try { e = truck.GetEnemy(prefab, pos, rot); } catch (Exception ex) { Plugin.L.LogWarning("GetEnemy: " + ex.Message); }
                if (e == null) e = UnityEngine.Object.Instantiate(prefab, pos, rot);
                if (e == null) continue;

                e.gameObject.SetActive(true);
                try { e.Restore(); } catch (Exception ex) { Plugin.L.LogWarning("Restore: " + ex.Message); }
                Place(e, pos, rot);
                try { e.SpawnRoaming(radius); } catch (Exception ex) { Plugin.L.LogWarning("SpawnRoaming: " + ex.Message); }
                if ((e.transform.position - pos).sqrMagnitude > 4f) Place(e, pos, rot);
                if (spawnShiny) try { e.SetShiny(true); } catch { }
                try { GameManager.Instance?.RegisterEnemy(e); } catch { }
                try { if (!truck.spawnedEnemies.Contains(e)) truck.spawnedEnemies.Add(e); } catch { }
                ok++;
            }
            catch (Exception ex) { Plugin.L.LogError(ex); }
        }
        SetStatus($"Spawned {ok}x {Nice(prefab.name)}");
    }

    static void Place(Enemy e, Vector3 pos, Quaternion rot)
    {
        e.transform.SetPositionAndRotation(pos, rot);
        try
        {
            if (e.rb != null)
            {
                e.rb.position = pos;
                e.rb.rotation = rot;
                if (!e.rb.isKinematic) { e.rb.linearVelocity = Vector3.zero; e.rb.angularVelocity = Vector3.zero; }
            }
        }
        catch { }
    }

    void SpawnCans()
    {
        var gm = GameManager.Instance;
        if (gm == null || gm.canProcessors == null || gm.canProcessors.Length == 0) { SetStatus("No can prefab found"); return; }
        var prefab = gm.canProcessors[0].canPrefab;
        int ok = 0, count = (int)canCount;
        for (int i = 0; i < count; i++)
        {
            try
            {
                var pos = SpawnPoint(i, count, 2f, 0.45f) + Vector3.up * 0.8f;
                var can = gm.GetCanFromPool(prefab, pos, Quaternion.identity);
                if (can == null) continue;
                can.gameObject.SetActive(true);
                can.Initialize(UnityEngine.Random.Range(0, 4), false, canShiny);
                can.price = (int)Math.Min(canValue, int.MaxValue);
                can.quantity = 1;
                can.transform.position = pos;
                if (can.rb != null) { can.rb.position = pos; if (!can.rb.isKinematic) can.rb.linearVelocity = Vector3.zero; }
                ok++;
            }
            catch (Exception ex) { Plugin.L.LogError(ex); }
        }
        SetStatus($"Spawned {ok} can(s) worth ${canValue:N0}");
    }

    // the slot machine comes with the "Feeling Lucky" mail - receive and accept it right away
    void UnlockCasino()
    {
        var mm = MailManager.Instance;
        if (mm == null) { SetStatus("Load a save first"); return; }
        try
        {
            if (!mm.HasReceived(MailId.FeelingLucky)) mm.Receive(MailId.FeelingLucky);
            var mails = mm.GetMails();
            if (mails != null)
                foreach (var m in mails)
                    if (m != null && m.id == MailId.FeelingLucky) { m.opened = true; m.accepted = true; }
            mm.ApplyReceivedMail(MailId.FeelingLucky, true);
            mm.ApplyAcceptedMail(MailId.FeelingLucky, true);
            mm.UpdateNotificationCounter(false);
            var gp = GameManager.Instance != null ? GameManager.Instance.gamblingPanel : null;
            if (gp != null && gp.unlocked != null && !gp.unlocked.activeSelf)
            {
                gp.unlocked.SetActive(true);
                if (gp.locked != null) gp.locked.gameObject.SetActive(false);
            }
            SetStatus("Casino unlocked - the slot machine is ready");
        }
        catch (Exception ex) { Plugin.L.LogError(ex); SetStatus("Could not unlock the casino"); }
    }

    void UnlockAllSkills()
    {
        var sm = SkillManager.Instance;
        if (sm == null || sm.skillNodes == null) { SetStatus("Skill tree not found"); return; }
        var sd = SaveManager.Instance != null ? SaveManager.Instance.CurrentSaveData : null;
        int count = 0;
        foreach (var node in sm.skillNodes)
        {
            var s = node != null ? node.skill : null;
            if (s == null || s.isPurchased) continue;
            try
            {
                s.isPurchased = true;
                s.ApplySkill();
                if (sd != null && sd.unlockedSkills != null && !sd.unlockedSkills.Contains(s.skillId)) sd.unlockedSkills.Add(s.skillId);
                count++;
            }
            catch (Exception ex) { Plugin.L.LogError(ex); }
        }
        try { GameManager.Instance?.skillTreeView?.RefreshNodeLockStates(); } catch (Exception ex) { Plugin.L.LogError(ex); }
        SetStatus($"Unlocked {count} skills");
    }

    void AddMoney(long amount)
    {
        var mm = MoneyManager.Instance;
        if (mm == null) return;
        mm.SetMoney(Math.Max(0, mm.Money + amount));
        SetStatus((amount >= 0 ? "+" : "−") + $"$ {Math.Abs(amount):N0}");
    }

    void AddPoints(int n)
    {
        var sm = SaveManager.Instance;
        if (sm == null || sm.CurrentSaveData == null) return;
        sm.CurrentSaveData.upgradePoints += n;
        try { PermanentUpgradeManager.Instance?.UpdatePointsText(); } catch { }
        SetStatus($"+{n} rebirth points");
    }
}
