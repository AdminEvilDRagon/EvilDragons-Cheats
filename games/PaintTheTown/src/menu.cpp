// The menu for Paint the Town (look and widgets come from shared/unreal).
#include "cheats.h"
#include <cmath>
#include <fstream>
#include <map>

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
    g_set.moneyIndex = I("MoneyIndex", 1);
    g_set.saveSettings = B("SaveSettings");
    g_notifySound = I("NotifySound", 1) != 0;
    if (g_set.saveSettings)
    {
        g_set.speedMul = F("Speed", 1); g_set.flySpeed = F("FlySpeed", 12);
        g_set.infJetpack = B("InfiniteJetpack"); g_set.infPaint = B("InfinitePaint");
    }
}

void Menu_SaveSettings()
{
    std::ofstream f(IniPath());
    f << "Theme=" << g_themeName << "\nKeyMenu=" << g_set.keyMenu << "\nKeyMoney=" << g_set.keyMoney << "\nKeyFly=" << g_set.keyFly
      << "\nMoneyIndex=" << g_set.moneyIndex << "\nSaveSettings=" << (int)g_set.saveSettings
      << "\nNotifySound=" << (int)g_notifySound << "\n";
    if (g_set.saveSettings)
        f << "Speed=" << g_set.speedMul << "\nFlySpeed=" << g_set.flySpeed
          << "\nInfiniteJetpack=" << (int)g_set.infJetpack << "\nInfinitePaint=" << (int)g_set.infPaint << "\n";
}

// ---------------- hotkeys ----------------
static const int kCoins[] = { 100, 1000, 10000, 100000 };

void Menu_HandleHotkeys()
{
    ReadKeys();
    if (HandleRebind()) return;
    if (Pressed(g_set.keyMenu)) g_menuOpen = !g_menuOpen;
    bool typing = ImGui::GetIO().WantTextInput;
    if (!typing && g_view.inGame && g_view.allowed)
    {
        if (Pressed(g_set.keyMoney)) Game_AddCoins(kCoins[g_set.moneyIndex & 3]);
        if (Pressed(g_set.keyFly)) { g_set.fly = !g_set.fly; Notify(g_set.fly ? "Fly mode on" : "Fly mode off"); }
    }
}

// ---------------- tabs ----------------
static int g_tab;
static const char* kTabs[] = { "Player", "Coins", "Upgrades", "Spawn", "World", "Teleport", "Settings" };
static const int kTabCount = 7, kSettingsTab = 6;

static void TabPlayer(const GameView&)
{
    if (BeginCard("Movement"))
    {
        if (Slider("Walk speed", &g_set.speedMul, 1, 5, "%.1fx")) Dirty();
        if (Btn("Reset speed", -1)) { g_set.speedMul = 1; Dirty(); }
        if (Toggle("Infinite jetpack", &g_set.infJetpack, "the jetpack never runs dry")) Dirty();
    }
    EndCard();
    if (BeginCard("Fly mode"))
    {
        std::string hint = "(" + KeyName(g_set.keyFly) + ")";
        Toggle("Fly / noclip", &g_set.fly, hint.c_str());
        if (Slider("Fly speed", &g_set.flySpeed, 4, 40, "%.0f m/s")) Dirty();
        Note("Fly where you look: WASD, Space up, Ctrl down, Shift faster. You fly through walls and buildings.");
    }
    EndCard();
}

static void TabCoins(const GameView& v)
{
    if (BeginCard("Coins"))
    {
        ImGui::Text("Coins"); ImGui::SameLine(); ImGui::TextColored(T->b, "%s", Money((long long)v.coins).substr(1).c_str());
        const char* labels[] = { "100", "1,000", "10,000", "100,000" };
        float w = Col(4);
        for (int i = 0; i < 4; i++) { if (i) ImGui::SameLine(); if (Chip(labels[i], g_set.moneyIndex == i, w)) { g_set.moneyIndex = i; Dirty(); } }
        w = Col(2);
        int a = kCoins[g_set.moneyIndex & 3];
        if (Btn(("Add " + Money(a).substr(1)).c_str(), w, true)) Game_AddCoins(a);
        ImGui::SameLine();
        if (Danger(("Remove " + Money(a).substr(1)).c_str(), w)) Game_AddCoins(-a);
        static int custom = 5000;
        ImGui::SetNextItemWidth(Col(2));
        ImGui::InputInt("##custom", &custom, 0, 0);
        if (custom < 0) custom = 0;
        ImGui::SameLine();
        if (Btn("Add custom amount", -1)) Game_AddCoins(custom);
        std::string k = "Hotkey " + KeyName(g_set.keyMoney) + " adds the selected amount.";
        Note(k.c_str());
    }
    EndCard();
}

static void TabUpgrades(const GameView& v)
{
    if (BeginCard("Skill tree"))
    {
        if (Btn("Max every upgrade", -1, true)) Game_BuyNode(-1);
        Note("Free - your coins stay where they are.");
        if (v.nodes.empty()) Note("Open this tab again in a moment - the upgrades are still loading.");
        for (size_t i = 0; i < v.nodes.size(); i++)
        {
            const NodeView& n = v.nodes[i];
            ImGui::PushID((int)i);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(n.name.c_str());
            if (!n.kind.empty()) { ImGui::SameLine(); ImGui::TextColored(kMuted, " %s", n.kind.c_str()); }
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 190);
            bool maxed = n.rank >= n.max;
            ImGui::TextColored(maxed ? T->b : kMuted, "%d / %d", n.rank, n.max);
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 96);
            if (maxed) ImGui::BeginDisabled();
            if (Btn(maxed ? "Max" : "+1", 96)) Game_BuyNode((int)i);
            if (maxed) ImGui::EndDisabled();
            ImGui::PopID();
        }
    }
    EndCard();
}

static void TabSpawn(const GameView& v)
{
    if (BeginCard("Tools"))
    {
        if (Btn("Unlock every tool", -1, true)) Game_GiveTool(-1);
        for (size_t i = 0; i < v.tools.size(); i++)
        {
            const ToolView& t = v.tools[i];
            ImGui::PushID((int)i);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(t.name.c_str());
            if (t.equipped) { ImGui::SameLine(); ImGui::TextColored(T->b, " in hand"); }
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 96);
            if (!t.owned) { if (Btn("Get", 96, true)) Game_GiveTool((int)i); }
            else if (!t.equipped) { if (Btn("Equip", 96)) Game_EquipTool((int)i); }
            else ImGui::TextColored(T->b, "owned");
            ImGui::PopID();
        }
    }
    EndCard();
    if (BeginCard("Drones"))
    {
        ImGui::Text("Drones"); ImGui::SameLine(); ImGui::TextColored(T->b, "%d", v.drones);
        float w = Col(2);
        if (Btn("+1 drone", w, true)) Game_AddDrones(1);
        ImGui::SameLine();
        if (Btn("+5 drones", w)) Game_AddDrones(5);
        Note("Drones paint the town for you.");
    }
    EndCard();
    if (BeginCard("Paint"))
    {
        ImGui::Text("Tank"); ImGui::SameLine(); ImGui::TextColored(T->b, "%.0f%%", v.paintFrac * 100);
        if (Toggle("Infinite paint", &g_set.infPaint, "the game's own endless-paint switch")) Dirty();
        if (Btn("Refill every tank", -1)) Game_RefillPaint();
    }
    EndCard();
}

static void TabWorld(const GameView& v)
{
    if (BeginCard("Areas"))
    {
        ImGui::Text("Town painted"); ImGui::SameLine(); ImGui::TextColored(T->b, "%.1f%%", v.city * 100);
        for (size_t i = 0; i < v.areas.size(); i++)
        {
            const AreaView& a = v.areas[i];
            ImGui::PushID((int)i);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(a.name.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 200);
            if (!a.unlocked) ImGui::TextColored(kMuted, "locked");
            else ImGui::TextColored(a.pct >= a.goal ? T->b : kMuted, "%.0f%% / %.0f%%", a.pct * 100, a.goal * 100);
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 96);
            bool done = a.pct >= a.goal || !a.unlocked;
            if (done) ImGui::BeginDisabled();
            if (Btn("Reach goal", 96)) Game_PaintArea((int)i);
            if (done) ImGui::EndDisabled();
            ImGui::PopID();
        }
        Note("Reach goal counts the area as painted up to its goal, so the next area opens. The walls keep their look.");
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
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(v.places[i].name.c_str());
            ImGui::SameLine(); ImGui::TextColored(kMuted, " %s", v.places[i].group.c_str());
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
    HotkeyEntry keys[] = { { "Open / close menu", &g_set.keyMenu }, { "Add coins", &g_set.keyMoney }, { "Fly mode", &g_set.keyFly } };
    HotkeysCard(keys, 3);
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
    ImGui::TextColored(kMuted, "EvilDragon's Cheats v" ED_VERSION "  -  unofficial mod");
}

// ---------------- main window ----------------
static bool g_themed;

void Menu_Draw()
{
    if (!g_themed) { ApplyTheme(g_set.theme); g_themed = true; }
    if (SaveDue()) Menu_SaveSettings();

    GameView v;
    { std::lock_guard<std::mutex> lk(g_viewLock); v = g_view; }

    ImGui::GetIO().MouseDrawCursor = g_menuOpen;
    DrawToast();
    if (!MenuVisible(g_menuOpen)) return;

    BeginMenuWindow(ED_GAME_NAME, g_set.keyMenu, kTabs, kTabCount, 4, &g_tab);
    if (g_tab != kSettingsTab) StatusCard(v.inGame, v.allowed);

    ImGui::BeginChild("##body", { 0, 0 }, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    bool lock = (!v.inGame || !v.allowed) && g_tab != kSettingsTab;
    if (lock) ImGui::BeginDisabled();
    switch (g_tab)
    {
    case 0: TabPlayer(v); break;
    case 1: TabCoins(v); break;
    case 2: TabUpgrades(v); break;
    case 3: TabSpawn(v); break;
    case 4: TabWorld(v); break;
    case 5: TabTeleport(v); break;
    case 6: TabSettings(v); break;
    }
    if (lock) ImGui::EndDisabled();
    ImGui::EndChild();
    EndMenuWindow();
}
