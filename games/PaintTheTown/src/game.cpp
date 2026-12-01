// Paint the Town game logic.
// The DLL stands in for GodotSteam: Godot loads it as a GDExtension, we pass the init on to the real library
// (renamed to *.original.dll) and keep the engine interface. Everything that touches the game runs on Godot's
// main thread in the main-loop frame callback; the menu only reads g_view and queues jobs.
#include "cheats.h"
#include "gd.h"
#include <cmath>
#include <cctype>

using namespace gd;

// ---------------- jobs ----------------
static std::mutex g_qLock;
static std::vector<std::function<void()>> g_queue;
void RunOnGame(std::function<void()> fn) { std::lock_guard<std::mutex> lk(g_qLock); g_queue.push_back(std::move(fn)); }
static void Result(const std::string& s, bool error = false) { Log("%s", s.c_str()); Notify(s, error); }

// ---------------- engine objects (only touched on the main thread) ----------------
struct Refs { V tree, root, game, scene, player, shop; };
static Refs* R;

static V S(const char* s) { return FromStr(s); }
static std::string Txt(const V& v) { return Text(v); }
static V Node(const V& from, const char* path) { V p = S(path); return Call(from, "get_node_or_null", { &p }); }
static V Key(const V& dict, const char* k) { V key = S(k); return Call(dict, "get", { &key }); }

static bool Refresh()
{
    if (!R) R = new Refs;
    R->tree = Call(Singleton("Engine"), "get_main_loop");
    if (R->tree.nil()) return false;
    R->root = Call(R->tree, "get_root");
    R->game = Node(R->root, "GameState");
    R->scene = Get(R->tree, "current_scene");
    R->player = R->scene.nil() ? V() : Get(R->scene, "player");
    R->shop = R->scene.nil() ? V() : Get(R->scene, "loja");
    return !R->game.nil() && !R->player.nil() && ToBool(Get(R->game, "playing"));
}

// ---------------- player variables, found by name once per player ----------------
struct Scaled { std::string name; double base; };
static void* g_playerSeen;
static std::vector<Scaled> g_speedVars;
static std::vector<std::string> g_fuelVars;

static std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

static void ScanPlayer()
{
    void* p = ToObj(R->player);
    if (p == g_playerSeen) return;
    g_playerSeen = p;
    g_speedVars.clear(); g_fuelVars.clear();
    V props = Call(R->player, "get_property_list");
    std::string all;
    for (int64_t i = 0; i < Size(props); i++)
    {
        V d = Index(props, i);
        if (!(ToInt(Key(d, "usage")) & 4096)) continue;
        std::string name = Txt(Key(d, "name"));
        V val = Get(R->player, name.c_str());
        all += name + "=" + Txt(val).substr(0, 40) + "  ";
        std::string l = Lower(name);
        if (val.type() == gd::FLOAT && (l.find("speed") != std::string::npos || l.find("veloc") != std::string::npos)
            && l.find("jet") == std::string::npos && l.find("fall") == std::string::npos && l.find("turn") == std::string::npos)
            g_speedVars.push_back({ name, Num(val) });
        if ((val.type() == gd::FLOAT || val.type() == gd::INT) && (l.find("fuel") != std::string::npos || l.find("combust") != std::string::npos))
            g_fuelVars.push_back(name);
    }
    Log("player vars: %s", all.c_str());
    std::string sv, fv;
    for (auto& s : g_speedVars) sv += s.name + " ";
    for (auto& f : g_fuelVars) fv += f + " ";
    Log("speed vars: %s| fuel vars: %s", sv.c_str(), fv.c_str());
}

// ---------------- data lists ----------------
struct NodeEntry { std::string id, name, kind; };
static std::vector<NodeEntry> g_nodes;
static std::vector<std::string> g_tools;     // tool ids
static std::vector<std::string> g_areas;     // area ids in order

static std::string Pretty(std::string id)
{
    for (char& c : id) if (c == '_') c = ' ';
    if (!id.empty()) id[0] = (char)toupper((unsigned char)id[0]);
    return id;
}

static std::string ShopName(const std::string& id)
{
    if (!R->shop.nil())
    {
        V v = S(id.c_str());
        bool ok = false;
        V n = Call(R->shop, "_name", { &v }, &ok);
        std::string s = ok ? Txt(n) : "";
        if (!s.empty() && s != "<null>" && s != id) return s;
    }
    return Pretty(id);
}

static void BuildLists()
{
    if (g_nodes.empty())
    {
        V list = Call(R->game, "tree_nodes");
        for (int64_t i = 0; i < Size(list); i++)
        {
            V e = Index(list, i);
            std::string id = e.type() == gd::DICTIONARY ? Txt(Key(e, "id")) : Txt(e);
            if (id.empty()) continue;
            V idv = S(id.c_str());
            V def = Call(R->game, "node_def", { &idv });
            std::string kind = def.type() == gd::DICTIONARY ? Txt(Key(def, "kind")) : "";
            g_nodes.push_back({ id, ShopName(id), kind == "<null>" ? "" : kind });
        }
        Log("%d tree nodes", (int)g_nodes.size());
    }
    if (g_tools.empty())
    {
        V tools = Get(R->game, "tools");
        for (int64_t i = 0; i < Size(tools); i++) { std::string id = Txt(Key(Index(tools, i), "id")); if (!id.empty()) g_tools.push_back(id); }
    }
    if (g_areas.empty())
    {
        V order = Get(R->game, "area_order");
        for (int64_t i = 0; i < Size(order); i++) g_areas.push_back(Txt(Index(order, i)));
    }
}

static bool ArrayHas(const V& arr, const std::string& s)
{
    for (int64_t i = 0; i < Size(arr); i++) if (Txt(Index(arr, i)) == s) return true;
    return false;
}

// ---------------- places ----------------
struct Place { std::string name, group; float pos[3]; };
static std::vector<Place> g_places;
static float g_slots[3][3];
static bool g_slotSet[3];

static void PlayerPos(float out[3]) { ToVec3(Get(R->player, "global_position"), out); }

static int g_walked;
static void Walk(const V& node, int depth)
{
    if (++g_walked > 40000 || depth > 14) return;
    V script = Call(node, "get_script");
    if (!script.nil())
    {
        std::string path = Txt(Get(script, "resource_path"));
        const char* name = nullptr; const char* group = nullptr;
        if (path.find("shop_van.gd") != std::string::npos) { name = "Paint shop"; group = "shop"; }
        else if (path.find("paint_refill.gd") != std::string::npos) { name = "Paint refill"; group = "refill"; }
        else if (path.find("world/radio.gd") != std::string::npos) { name = "Radio"; group = "collectible"; }
        else if (path.find("world/note.gd") != std::string::npos) { name = "Note"; group = "collectible"; }
        if (name)
        {
            Place p{ name, group };
            ToVec3(Get(node, "global_position"), p.pos);
            p.pos[1] += 1.0f;
            g_places.push_back(p);
        }
    }
    V kids = Call(node, "get_children");
    int64_t n = Size(kids);
    for (int64_t i = 0; i < n; i++) Walk(Index(kids, i), depth + 1);
}

static void BuildPlaces()
{
    g_places.clear();
    V spawn = Get(R->scene, "spawn");
    if (!spawn.nil()) { Place p{ "Start", "street" }; ToVec3(Get(spawn, "global_position"), p.pos); p.pos[1] += 0.5f; g_places.push_back(p); }
    g_walked = 0;
    V world = Get(R->scene, "mundo");
    Walk(world.nil() ? R->scene : world, 0);
    // number repeated names
    for (size_t i = 0; i < g_places.size(); i++)
    {
        int count = 0, index = 0;
        for (size_t j = 0; j < g_places.size(); j++) if (g_places[j].name == g_places[i].name) { count++; if (j < i) index++; }
        if (count > 1 && g_places[i].name.find(' ') == std::string::npos) g_places[i].name += " " + std::to_string(index + 1);
        else if (count > 1) g_places[i].name += " " + std::to_string(index + 1);
    }
}

static void TeleportNow(const float p[3])
{
    Set(R->player, "global_position", FromVec3(p[0], p[1], p[2]));
    Set(R->player, "velocity", FromVec3(0, 0, 0));
}

// ---------------- fly (our own: the camera decides the direction) ----------------
static bool g_flying;
static float g_flyPos[3];
static int64_t g_oldLayer, g_oldMask;
static ULONGLONG g_lastTick;

static void Fly(float dt)
{
    bool want = g_set.fly;
    if (want && !g_flying)
    {
        PlayerPos(g_flyPos);
        g_oldLayer = ToInt(Get(R->player, "collision_layer"));
        g_oldMask = ToInt(Get(R->player, "collision_mask"));
        Set(R->player, "collision_mask", FromInt(0));
        g_flying = true;
    }
    else if (!want && g_flying)
    {
        Set(R->player, "collision_mask", FromInt(g_oldMask));
        Set(R->player, "velocity", FromVec3(0, 0, 0));
        g_flying = false;
        return;
    }
    if (!g_flying) return;
    float move[3] = {};
    if (!g_menuOpen && GameFocused())
    {
        V vp = Call(R->player, "get_viewport");
        V cam = Call(vp, "get_camera_3d");
        float fwd[3] = { 0, 0, -1 }, right[3] = { 1, 0, 0 };
        if (!cam.nil())
        {
            V basis = Get(Get(cam, "global_transform"), "basis");
            float z[3], x[3];
            ToVec3(Get(basis, "z"), z); ToVec3(Get(basis, "x"), x);
            for (int i = 0; i < 3; i++) { fwd[i] = -z[i]; right[i] = x[i]; }
        }
        auto key = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
        float f = (key('W') ? 1.f : 0.f) - (key('S') ? 1.f : 0.f);
        float r = (key('D') ? 1.f : 0.f) - (key('A') ? 1.f : 0.f);
        float u = (key(VK_SPACE) ? 1.f : 0.f) - (key(VK_CONTROL) ? 1.f : 0.f);
        for (int i = 0; i < 3; i++) move[i] = fwd[i] * f + right[i] * r;
        move[1] += u;
        float len = sqrtf(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
        float speed = g_set.flySpeed * (key(VK_SHIFT) ? 3.f : 1.f);
        if (len > 0.001f) for (int i = 0; i < 3; i++) move[i] = move[i] / len * speed * dt;
    }
    for (int i = 0; i < 3; i++) g_flyPos[i] += move[i];
    TeleportNow(g_flyPos);
}

// ---------------- per frame ----------------
static int g_frames;
static bool g_mouseFreed, g_paintSet;
static float g_speedSet = -1;
static ULONGLONG g_nextView, g_nextPlaces;

static void Frame()
{
    g_frames++;
    ULONGLONG now = GetTickCount64();
    float dt = g_lastTick ? (now - g_lastTick) / 1000.0f : 0.016f;
    if (dt > 0.1f) dt = 0.1f;
    g_lastTick = now;
    if (!Refresh()) { std::lock_guard<std::mutex> lk(g_viewLock); g_view.inGame = g_view.allowed = false; g_flying = false; return; }
    ScanPlayer();
    BuildLists();

    std::vector<std::function<void()>> jobs;
    { std::lock_guard<std::mutex> lk(g_qLock); jobs.swap(g_queue); }
    for (auto& j : jobs) j();

    // movement
    if (g_set.speedMul != g_speedSet)
    {
        for (auto& s : g_speedVars) Set(R->player, s.name.c_str(), FromFloat(s.base * g_set.speedMul));
        g_speedSet = g_set.speedMul;
    }
    Fly(dt);
    if (g_set.infJetpack)
    {
        V maxFuel = Call(R->player, "jet_fuel_max");
        for (auto& f : g_fuelVars) Set(R->player, f.c_str(), maxFuel);
    }
    if (g_set.infPaint != g_paintSet) { Set(R->game, "infinite_paint", FromBool(g_set.infPaint)); g_paintSet = g_set.infPaint; }
    else if (g_set.infPaint && !ToBool(Get(R->game, "infinite_paint"))) Set(R->game, "infinite_paint", FromBool(true));

    // free the mouse while the menu is open
    V input = Singleton("Input");
    if (g_menuOpen) { if (ToInt(Get(input, "mouse_mode")) != 0) Set(input, "mouse_mode", FromInt(0)); g_mouseFreed = true; }
    else if (g_mouseFreed) { Set(input, "mouse_mode", FromInt(2)); g_mouseFreed = false; }

    if (now < g_nextView) return;
    g_nextView = now + 300;
    if (now >= g_nextPlaces) { BuildPlaces(); g_nextPlaces = now + 30000; }

    GameView v;
    v.inGame = v.allowed = true;
    v.coins = Num(Get(R->game, "coins_f"));
    V tid = Get(R->game, "tool_id");
    v.paintFrac = Num(Call(R->game, "paint_frac", { &tid }));
    v.drones = (int)ToInt(Get(R->game, "drones"));
    v.city = Num(Call(R->game, "city_progress"));
    for (auto& n : g_nodes)
    {
        V id = S(n.id.c_str());
        v.nodes.push_back({ n.name, n.kind, (int)ToInt(Call(R->game, "rank", { &id })), (int)ToInt(Call(R->game, "node_max", { &id })) });
    }
    V owned = Get(R->game, "owned_tools");
    std::string cur = Txt(tid);
    for (auto& t : g_tools) v.tools.push_back({ ShopName(t), ArrayHas(owned, t), t == cur });
    for (auto& a : g_areas)
    {
        V id = S(a.c_str());
        V area = Key(Get(R->game, "areas"), a.c_str());
        v.areas.push_back({ Pretty(a), Num(Call(R->game, "area_pct", { &id })), Num(Key(area, "goal")), ToBool(Call(R->game, "area_unlocked", { &id })) });
    }
    float me[3]; PlayerPos(me);
    for (auto& p : g_places)
    {
        float dx = p.pos[0] - me[0], dy = p.pos[1] - me[1], dz = p.pos[2] - me[2];
        v.places.push_back({ p.name, p.group, sqrt(dx * dx + dy * dy + dz * dz) });
    }
    for (int i = 0; i < 3; i++) v.slot[i] = g_slotSet[i];
    std::lock_guard<std::mutex> lk(g_viewLock);
    g_view = v;
}

static int SafeFrame()
{
    __try { Frame(); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
static void OnFrame() { if (SafeFrame()) Log("game frame crashed - skipped"); }

// ---------------- extension entry (stands in for GodotSteam) ----------------
// install.bat looks for this export to tell our DLL from the real libgodotsteam
extern "C" __declspec(dllexport) const char EvilDragonCheatsProxy[] = "EvilDragon's Cheats - Paint the Town";

using InitFn = Bool (*)(GetProc, void*, Init*);
static std::wstring ExeDir()
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring d(exe);
    return d.substr(0, d.find_last_of(L"\\/") + 1);
}

extern "C" __declspec(dllexport) Bool godotsteam_init(GetProc gp, void* library, Init* init)
{
    HMODULE h = LoadLibraryW((ExeDir() + L"libgodotsteam.windows.template_release.x86_64.original.dll").c_str());
    InitFn orig = h ? (InitFn)GetProcAddress(h, "godotsteam_init") : nullptr;
    if (!orig) Log("original libgodotsteam not found - Steam features will be missing");
    Bool ok = orig ? orig(gp, library, init) : 0;
    if (Load(gp))
    {
        static MainLoopCallbacks cb{ nullptr, nullptr, OnFrame };
        api.register_main_loop_callbacks(library, &cb);
        Log("hooked into the engine");
    }
    else Log("engine interface not found - wrong game version?");
    return ok;
}

// the overlay starts only once the game renders frames
void Game_Init() { while (g_frames < 120) Sleep(100); }

// ---------------- actions ----------------
void Game_AddCoins(double amount)
{
    RunOnGame([=] {
        double before = Num(Get(R->game, "coins_f"));
        double target = before + amount;
        if (target < 0) target = 0;
        V cost = FromFloat(before - target);   // spend() with a negative cost pays out
        Call(R->game, "spend", { &cost });
        if (fabs(Num(Get(R->game, "coins_f")) - target) > 0.01)
        {
            Set(R->game, "coins_f", FromFloat(target));
            V sig = FromName("coins_changed");
            Call(R->game, "emit_signal", { &sig });
        }
        char b[96]; snprintf(b, sizeof b, "%s %.0f coins  (now %.0f)", amount >= 0 ? "Added" : "Removed", fabs(amount), Num(Get(R->game, "coins_f")));
        Result(b);
    });
}

void Game_BuyNode(int index)
{
    RunOnGame([=] {
        int done = 0;
        for (size_t i = 0; i < g_nodes.size(); i++)
        {
            if (index >= 0 && (int)i != index) continue;
            V id = S(g_nodes[i].id.c_str());
            int rank = (int)ToInt(Call(R->game, "rank", { &id }));
            int max = (int)ToInt(Call(R->game, "node_max", { &id }));
            if (rank >= max) continue;
            V r = FromInt(index >= 0 ? rank + 1 : max);
            Call(R->game, "grant", { &id, &r });
            done++;
        }
        V sig = FromName("inventory_changed");
        Call(R->game, "emit_signal", { &sig });
        if (index >= 0) Result(done ? g_nodes[index].name + " upgraded" : g_nodes[index].name + " is already maxed", done == 0);
        else Result(done ? "Every upgrade maxed" : "Everything is already maxed");
    });
}

void Game_GiveTool(int index)
{
    RunOnGame([=] {
        V owned = Get(R->game, "owned_tools");
        int n = 0;
        for (size_t i = 0; i < g_tools.size(); i++)
        {
            if (index >= 0 && (int)i != index) continue;
            if (ArrayHas(owned, g_tools[i])) continue;
            V id = S(g_tools[i].c_str());
            Call(owned, "append", { &id });
            n++;
        }
        Call(R->game, "refill_all");
        V sig = FromName("inventory_changed");
        Call(R->game, "emit_signal", { &sig });
        Result(n ? (index >= 0 ? ShopName(g_tools[index]) + " unlocked" : std::to_string(n) + " tools unlocked") : std::string("Already unlocked"));
    });
}

void Game_EquipTool(int index)
{
    RunOnGame([=] {
        if (index < 0 || index >= (int)g_tools.size()) return;
        V id = S(g_tools[index].c_str());
        Call(R->game, "select_tool", { &id });
        Result(ShopName(g_tools[index]) + " in your hands");
    });
}

void Game_AddDrones(int n)
{
    RunOnGame([=] {
        int d = (int)ToInt(Get(R->game, "drones")) + n;
        Set(R->game, "drones", FromInt(d));
        Call(R->game, "_rebuild_derived");
        V sig = FromName("inventory_changed");
        Call(R->game, "emit_signal", { &sig });
        Result(std::to_string(n) + (n == 1 ? " drone" : " drones") + " added (" + std::to_string(d) + " now)");
    });
}

void Game_RefillPaint()
{
    RunOnGame([] { Call(R->game, "refill_all"); Result("Paint refilled"); });
}

void Game_PaintArea(int index)
{
    RunOnGame([=] {
        if (index < 0 || index >= (int)g_areas.size()) return;
        V id = S(g_areas[index].c_str());
        V area = Key(Get(R->game, "areas"), g_areas[index].c_str());
        double total = Num(Key(area, "total")), painted = Num(Key(area, "painted")), goal = Num(Key(area, "goal"));
        double need = total * (goal > 0 ? goal : 1.0) - painted + 0.5;
        if (need <= 0) { Result(Pretty(g_areas[index]) + " already reached its goal"); return; }
        V m2 = FromFloat(need);
        Call(R->game, "add_paint", { &id, &m2 });
        Result(Pretty(g_areas[index]) + " goal reached - the next area opens");
    });
}

void Game_Teleport(int place)
{
    RunOnGame([=] {
        if (place < 0 || place >= (int)g_places.size()) return;
        TeleportNow(g_places[place].pos);
        if (g_flying) for (int i = 0; i < 3; i++) g_flyPos[i] = g_places[place].pos[i];
        Result("Teleported to " + g_places[place].name);
    });
}

void Game_SavePos(int slot)
{
    RunOnGame([=] { PlayerPos(g_slots[slot]); g_slotSet[slot] = true; Result("Position " + std::to_string(slot + 1) + " saved"); });
}

void Game_LoadPos(int slot)
{
    RunOnGame([=] {
        if (!g_slotSet[slot]) return;
        TeleportNow(g_slots[slot]);
        if (g_flying) for (int i = 0; i < 3; i++) g_flyPos[i] = g_slots[slot][i];
        Result("Teleported to position " + std::to_string(slot + 1));
    });
}
