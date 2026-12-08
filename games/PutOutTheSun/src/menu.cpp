// The menu for Put Out The Sun (look and widgets come from shared/unreal).
#include "cheats.h"
#include <fstream>
#include <map>
#include <cmath>

Settings g_set;
GameView g_view;
std::mutex g_viewLock;
bool g_menuOpen;

// ---------------- settings file ----------------
static std::string IniPath() { return ModDir() + ED_FILE_BASE ".ini"; }

void Menu_LoadSettings()
{
    std::ifstream f(IniPath());
    std::map<std::string, std::string> kv;
    std::string line;
    while (std::getline(f, line))
    {
        auto eq = line.find('=');
        if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    auto I = [&](const char* k, int d) { auto it = kv.find(k); return it == kv.end() ? d : atoi(it->second.c_str()); };
    auto F = [&](const char* k, float d) { auto it = kv.find(k); return it == kv.end() ? d : (float)atof(it->second.c_str()); };
    auto B = [&](const char* k) { return I(k, 0) != 0; };
    if (kv.count("Theme")) g_set.theme = kv["Theme"];
    g_set.keyMenu = I("KeyMenu", VK_F1);
    g_set.keyMoney = I("KeyMoney", VK_F2);
    g_set.keyFly = I("KeyFly", VK_F3);
    g_set.keyWater = I("KeyWater", VK_F4);
    g_set.moneyIndex = I("MoneyIndex", 1);
    g_set.saveSettings = B("SaveSettings");
    g_notifySound = I("NotifySound", 1) != 0;
    if (g_set.saveSettings)
    {
        g_set.speedMul = F("Speed", 1); g_set.jumpMul = F("Jump", 1); g_set.flySpeed = F("FlySpeed", 1);
        g_set.infJetpack = B("InfiniteFuel"); g_set.noBurn = B("NoBurn"); g_set.infWater = B("InfiniteWater");
        g_set.noCooldown = B("NoCooldowns");
        g_set.earnMul = F("EarnMultiplier", 1);
    }
}

void Menu_SaveSettings()
{
    std::ofstream f(IniPath());
    f << "Theme=" << g_themeName << "\nKeyMenu=" << g_set.keyMenu << "\nKeyMoney=" << g_set.keyMoney << "\nKeyFly=" << g_set.keyFly
      << "\nKeyWater=" << g_set.keyWater << "\nMoneyIndex=" << g_set.moneyIndex << "\nSaveSettings=" << (int)g_set.saveSettings
      << "\nNotifySound=" << (int)g_notifySound << "\n";
    if (g_set.saveSettings)
        f << "Speed=" << g_set.speedMul << "\nJump=" << g_set.jumpMul << "\nFlySpeed=" << g_set.flySpeed
          << "\nInfiniteFuel=" << (int)g_set.infJetpack << "\nNoBurn=" << (int)g_set.noBurn << "\nInfiniteWater=" << (int)g_set.infWater << "\nNoCooldowns=" << (int)g_set.noCooldown
          << "\nEarnMultiplier=" << g_set.earnMul << "\n";
}

// ---------------- hotkeys ----------------
static const int kMoney[] = { 1000, 10000, 100000, 1000000 };

static bool Live(const GameView& v) { return v.inGame && GetTickCount64() - v.tick < 1500; }

void Menu_HandleHotkeys()
{
    ReadKeys();
    if (HandleRebind()) return;
    if (Pressed(g_set.keyMenu)) g_menuOpen = !g_menuOpen;
    bool typing = ImGui::GetIO().WantTextInput;
    GameView v;
    { std::lock_guard<std::mutex> lk(g_viewLock); v.inGame = g_view.inGame; v.tick = g_view.tick; v.allowed = g_view.allowed; }
    if (!typing && Live(v) && v.allowed)
    {
        if (Pressed(g_set.keyMoney)) { int a = kMoney[g_set.moneyIndex & 3]; Game_AddMoney(a); }
        if (Pressed(g_set.keyFly)) { g_set.fly = !g_set.fly; Notify(g_set.fly ? "Fly mode ON" : "Fly mode OFF"); }
        if (Pressed(g_set.keyWater)) Game_FillWater();
    }
}

// ---------------- helpers ----------------
static void RowLabel(const std::string& name, const char* tag = nullptr)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name.c_str());
    if (tag && *tag) { ImGui::SameLine(); ImGui::TextColored(kMuted, " %s", tag); }
}

// ---------------- tabs ----------------
static int g_tab;
static const char* kTabs[] = { "Player", "Money", "Upgrades", "Spawn", "Sun", "Teleport", "Settings" };
static const int kTabCount = 7, kSettingsTab = 6;

static void TabPlayer(const GameView& v)
{
    if (BeginCard("Movement"))
    {
        if (Slider("Walk speed", &g_set.speedMul, 1, 5, "%.1fx")) Dirty();
        if (Slider("Jump height", &g_set.jumpMul, 1, 5, "%.1fx")) Dirty();
        if (Btn("Reset movement", -1)) { g_set.speedMul = 1; g_set.jumpMul = 1; Dirty(); }
    }
    EndCard();
    if (BeginCard("Fly mode"))
    {
        std::string hint = "(" + KeyName(g_set.keyFly) + ")";
        Toggle("Fly / noclip", &g_set.fly, hint.c_str());
        if (Slider("Fly speed", &g_set.flySpeed, 0.5f, 5, "%.1fx")) Dirty();
        Note("Fly where you look: W A S D, Space up, Ctrl down, Shift faster. You fly through everything.");
    }
    EndCard();
    if (BeginCard("Survival"))
    {
        if (Toggle("Infinite fuel", &g_set.infJetpack, "jetpack and vehicle tanks never run dry")) Dirty();
        if (Toggle("Fireproof", &g_set.noBurn, "you never catch fire or turn to ash")) Dirty();
    }
    EndCard();
    if (BeginCard("Water"))
    {
        ImGui::Text("Tank"); ImGui::SameLine();
        ImGui::TextColored(T->b, "%.0f / %.0f L", v.tank, v.tankMax);
        std::string fill = "Fill the tank (" + KeyName(g_set.keyWater) + ")";
        if (Btn(fill.c_str(), -1, true)) Game_FillWater();
        if (Toggle("Infinite water", &g_set.infWater, "water gun, spit and pee never run dry")) Dirty();
    }
    EndCard();
    if (BeginCard("Cooldowns"))
    {
        if (Toggle("No cooldowns", &g_set.noCooldown, "no waiting for anything")) Dirty();
        Note("Every gun fires without pause, no reloads, bombs, waves and surfing are ready at once, spit, pickaxe and remote too.");
    }
    EndCard();
}

static void TabMoney(const GameView& v)
{
    if (BeginCard("Money"))
    {
        ImGui::Text("Credits"); ImGui::SameLine();
        ImGui::TextColored(T->b, "%s", Money((long long)v.money).c_str());
        const char* labels[] = { "1,000", "10,000", "100,000", "1,000,000" };
        float w = Col(4);
        for (int i = 0; i < 4; i++) { if (i) ImGui::SameLine(); if (Chip(labels[i], g_set.moneyIndex == i, w)) { g_set.moneyIndex = i; Dirty(); } }
        w = Col(2);
        int a = kMoney[g_set.moneyIndex & 3];
        if (Btn(("Add " + Money(a)).c_str(), w, true)) Game_AddMoney(a);
        ImGui::SameLine();
        if (Danger(("Remove " + Money(a)).c_str(), w)) Game_AddMoney(-a);
        static int custom = 50000;
        ImGui::SetNextItemWidth(Col(2));
        ImGui::InputInt("##custom", &custom, 0, 0);
        if (custom < 0) custom = 0;
        ImGui::SameLine();
        if (Btn("Add custom amount", -1)) Game_AddMoney(custom);
        std::string k = "Hotkey " + KeyName(g_set.keyMoney) + " adds the selected amount.";
        Note(k.c_str());
    }
    EndCard();
    if (BeginCard("Earnings"))
    {
        if (Slider("Money multiplier", &g_set.earnMul, 1, 50, "%.0fx")) Dirty();
        Note("Every bit of the sun you put out pays more.");
    }
    EndCard();
}

static void TabUpgrades(const GameView& v)
{
    if (BeginCard("Upgrades"))
    {
        if (Btn("Max all upgrades", -1, true)) Game_Upgrade(-1, 1);
        Note("Free - your credits stay.");
        if (v.upgrades.empty()) Note("Open this tab again in a moment - the upgrades are still loading.");
        for (size_t i = 0; i < v.upgrades.size(); i++)
        {
            const UpgradeView& u = v.upgrades[i];
            if (u.max < 0) continue;
            bool maxed = u.max > 0 && u.level >= u.max;
            ImGui::PushID((int)i);
            RowLabel(u.name);
            if (!u.desc.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", u.desc.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 230);
            ImGui::TextColored(maxed ? T->b : kMuted, "%d / %d", u.level, u.max);
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 150);
            if (maxed) ImGui::BeginDisabled();
            if (Btn("+1", 70)) Game_Upgrade((int)i, 0);
            ImGui::SameLine();
            if (Btn(maxed ? "Max" : "Max", 74, true)) Game_Upgrade((int)i, 1);
            if (maxed) ImGui::EndDisabled();
            ImGui::PopID();
        }
    }
    EndCard();
}

static void ItemRows(const std::vector<ItemView>& items, int idBase, void (*get)(int))
{
    for (size_t i = 0; i < items.size(); i++)
    {
        const ItemView& it = items[i];
        if (it.price < 0 || it.name.empty()) continue;
        ImGui::PushID(idBase + (int)i);
        RowLabel(it.name);
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 200);
        ImGui::TextColored(kMuted, "%s", Money((long long)it.price).c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 96);
        if (it.owned) ImGui::BeginDisabled();
        if (Btn(it.owned ? "Owned" : "Get", 96, !it.owned)) get((int)i);
        if (it.owned) ImGui::EndDisabled();
        ImGui::PopID();
    }
}

static void TabSpawn(const GameView& v)
{
    if (BeginCard("Water guns"))
    {
        if (Btn("Get every gun", -1, true)) Game_GiveGun(-1);
        ItemRows(v.guns, 1000, Game_GiveGun);
        Note("Free - the gun goes straight into your hotbar.");
    }
    EndCard();
    if (BeginCard("Personal items"))
    {
        if (v.personal.empty()) Note("Nothing in the shop yet.");
        ItemRows(v.personal, 2000, Game_GivePersonal);
        Note("Free - the shop hands it to you and your credits stay.");
    }
    EndCard();
    if (BeginCard("Ice"))
    {
        float w = Col(3);
        if (Btn("1 ice chunk", w, true)) Game_SpawnIce(1);
        ImGui::SameLine();
        if (Btn("5 ice chunks", w)) Game_SpawnIce(5);
        ImGui::SameLine();
        if (Btn("10 ice chunks", w)) Game_SpawnIce(10);
        if (Btn("Ice orb", -1)) Game_SpawnOrb();
        Note("Ice chunks land in front of you - throw them into a water well.");
    }
    EndCard();
    if (BeginCard("Water balloons"))
    {
        ImGui::Text("You carry"); ImGui::SameLine(); ImGui::TextColored(T->b, "%d", v.balloons);
        float w = Col(2);
        if (Btn("+5 balloons", w, true)) Game_AddBalloons(5);
        ImGui::SameLine();
        if (Btn("+20 balloons", w)) Game_AddBalloons(20);
    }
    EndCard();
}

static void TabSun(const GameView& v)
{
    if (BeginCard("The sun"))
    {
        ImGui::Text("Put out"); ImGui::SameLine();
        ImGui::TextColored(T->b, "%.1f %%", v.sun * 100);
        ImGui::ProgressBar(v.sun, { -1, 8 }, "");
        float w = Col(3);
        if (Btn("25 %", w)) Game_SunOut(25);
        ImGui::SameLine();
        if (Btn("50 %", w)) Game_SunOut(50);
        ImGui::SameLine();
        if (Btn("90 %", w)) Game_SunOut(90);
        if (Danger("Put out the sun (100 %)", -1)) Game_SunOut(100);
        Note("100 % ends the game - the ending plays.");
    }
    EndCard();
    if (BeginCard("Water wells"))
    {
        if (Btn("Fill every water well", -1, true)) Game_FillWells();
    }
    EndCard();
    if (BeginCard("Outposts"))
    {
        if (v.regions.empty()) Note("Nothing found yet.");
        for (size_t i = 0; i < v.regions.size(); i++)
        {
            const RegionView& r = v.regions[i];
            ImGui::PushID(3000 + (int)i);
            RowLabel(r.name, r.open ? "open" : "locked");
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 200);
            if (r.open) ImGui::BeginDisabled();
            if (Btn("Open", 96)) Game_OpenRegion((int)i, false);
            if (r.open) ImGui::EndDisabled();
            ImGui::SameLine();
            if (Btn("Finish", 96, true)) Game_OpenRegion((int)i, true);
            ImGui::PopID();
        }
        Note("Open unlocks the outpost, Finish puts out its part of the sun.");
    }
    EndCard();
}

static void TabTeleport(const GameView& v)
{
    if (BeginCard("Places"))
    {
        if (v.places.empty()) Note("Nothing found yet.");
        for (size_t i = 0; i < v.places.size(); i++)
        {
            ImGui::PushID((int)i);
            RowLabel(v.places[i].name, v.places[i].group.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 190);
            ImGui::TextColored(kMuted, "%.0f m", v.places[i].dist);
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 96);
            if (Btn("Go", 96, true)) Game_Teleport((int)i);
            ImGui::PopID();
        }
    }
    EndCard();
    if (BeginCard("Saved positions"))
    {
        for (int i = 0; i < 3; i++)
        {
            ImGui::PushID(100 + i);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("Slot %d", i + 1);
            ImGui::SameLine(90);
            ImGui::TextColored(v.slot[i] ? T->b : kMuted, v.slot[i] ? "saved" : "empty");
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 190);
            if (Btn("Save here", 100)) Game_SavePos(i);
            ImGui::SameLine();
            if (!v.slot[i]) ImGui::BeginDisabled();
            if (Btn("Go", 82, true)) Game_LoadPos(i);
            if (!v.slot[i]) ImGui::EndDisabled();
            ImGui::PopID();
        }
    }
    EndCard();
}

static void TabSettings(const GameView&)
{
    ThemeCard();
    HotkeyEntry keys[] = { { "Open / close menu", &g_set.keyMenu }, { "Add money", &g_set.keyMoney }, { "Fly mode", &g_set.keyFly }, { "Fill water tank", &g_set.keyWater } };
    HotkeysCard(keys, 4);
    if (BeginCard("Notifications"))
    {
        if (Toggle("Notification sound", &g_notifySound, "a soft click with every message")) { Dirty(); if (g_notifySound) Notify("Notification sound on"); }
    }
    EndCard();
    if (BeginCard("Save Settings"))
    {
        if (Toggle("Save Settings", &g_set.saveSettings, "cheats stay on next time")) Dirty();
    }
    EndCard();
    ImGui::TextColored(kMuted, "EvilDragon's Cheats v" ED_VERSION);
}

// ---------------- main window ----------------
static bool g_themed;

void Menu_Draw()
{
    if (!g_themed) { ApplyTheme(g_set.theme); g_themed = true; }
    if (SaveDue()) Menu_SaveSettings();

    GameView v;
    { std::lock_guard<std::mutex> lk(g_viewLock); v = g_view; }
    v.inGame = Live(v);

    ImGui::GetIO().MouseDrawCursor = g_menuOpen;
    DrawToast();
    if (!MenuVisible(g_menuOpen)) return;

    BeginMenuWindow(ED_GAME_NAME, g_set.keyMenu, kTabs, kTabCount, 4, &g_tab);
    if (g_tab != kSettingsTab)
    {
        StatusCard(v.inGame, v.allowed);
        if (v.inGame && !v.allowed) ImGui::TextColored(kRed, "Cheats only work in single player - not with other players.");
    }

    ImGui::BeginChild("##body", { 0, 0 }, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    bool lock = (!v.inGame || !v.allowed) && g_tab != kSettingsTab;
    if (lock) ImGui::BeginDisabled();
    switch (g_tab)
    {
    case 0: TabPlayer(v); break;
    case 1: TabMoney(v); break;
    case 2: TabUpgrades(v); break;
    case 3: TabSpawn(v); break;
    case 4: TabSun(v); break;
    case 5: TabTeleport(v); break;
    case 6: TabSettings(v); break;
    }
    if (lock) ImGui::EndDisabled();
    ImGui::EndChild();
    EndMenuWindow();
}
