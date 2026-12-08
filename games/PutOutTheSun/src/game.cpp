// Put Out The Sun game logic. Everything that touches the game runs on Unity's main thread inside the
// TeamEconomy.Update hook; the menu only reads g_view and queues jobs with RunOnGame.
// The game is co-op (Netcode for GameObjects). The cheats only run while you are the host and alone.
#include "cheats.h"
#include "il2cpp.h"
#include "MinHook.h"
#include <unordered_map>

using namespace il2;

static std::mutex g_qLock;
static std::vector<std::function<void()>> g_queue;

void RunOnGame(std::function<void()> fn)
{
    std::lock_guard<std::mutex> lk(g_qLock);
    g_queue.push_back(std::move(fn));
}

static void Result(const std::string& s, bool error = false)
{
    Log("%s", s.c_str());
    Notify(s, error);
}

// ---------------- classes and methods ----------------
static Image *gImg, *gCore, *gNet, *gPhys;
static Class *cEco, *cWater, *cMotor, *cAvatar, *cJet, *cFire, *cExpo, *cSpit, *cPee, *cSling, *cBalloons, *cInv;
static Class *cPick, *cRemote, *cBomb, *cRide;
static Class *cIce, *cWell, *cOutpost, *cLayout, *cRegions, *cSun, *cRoulette, *cDev, *cShop, *cGate;
static Class *cNetMgr, *cObject, *cComponent, *cTransform, *cCursor, *cTime, *cCollider, *cUpgrade, *cWeapon, *cPersonal;

static Class* G(const char* ns, const char* name)
{
    Class* c = class_from_name(gImg, ns, name);
    if (!c) Log("class not found: %s.%s", ns, name);
    return c;
}

static std::unordered_map<std::string, Method*> g_methods;
static Method* M(Class* c, const char* name, int args)
{
    std::string key = std::to_string((uintptr_t)c) + name + std::to_string(args);
    auto it = g_methods.find(key);
    if (it != g_methods.end()) return it->second;
    Method* m = c ? FindMethod(c, name, args) : nullptr;
    if (!m) Log("method not found: %s (%d)", name, args);
    return g_methods[key] = m;
}

static size_t Off(Class* c, const char* name)
{
    Field* f = c ? class_get_field_from_name(c, name) : nullptr;
    if (!f) { Log("field not found: %s", name); return 0; }
    return field_get_offset(f);
}

static Object* Call(Class* c, const char* name, void* self, std::initializer_list<void*> args = {})
{
    Method* m = M(c, name, (int)args.size());
    if (!m) return nullptr;
    void* a[8] = {};
    int i = 0;
    for (void* p : args) a[i++] = p;
    Object* exc = nullptr;
    Object* r = runtime_invoke(m, self, a, &exc);
    if (exc) { Log("%s threw an exception", name); return nullptr; }
    return r;
}
// calls a method of the object's own class (generic instances like NetworkVariable<float>)
static Object* CallOn(void* obj, const char* name, std::initializer_list<void*> args = {})
{
    return obj ? Call(object_get_class((Object*)obj), name, obj, args) : nullptr;
}
template <class T> static T Ret(Object* o, T fallback = T{}) { return o ? *(T*)object_unbox(o) : fallback; }
static std::string Name(void* def, Class* c, const char* field = "displayName")
{
    size_t off = Off(c, field);
    return def && off ? Utf8(At<String*>(def, off)) : std::string();
}

// ---------------- game objects ----------------
static void* Inst(Class* c, const char* prop = "get_Local") { return c ? Call(c, prop, nullptr) : nullptr; }
static void* Eco() { return Inst(cEco, "get_Instance"); }
static void* TransformOf(void* comp) { return comp ? Call(cComponent, "get_transform", comp) : nullptr; }
static Vec3 Pos(void* comp) { void* t = TransformOf(comp); return t ? Ret<Vec3>(Call(cTransform, "get_position", t)) : Vec3{}; }
static Vec3 Up(void* comp) { void* t = TransformOf(comp); return t ? Ret<Vec3>(Call(cTransform, "get_up", t)) : Vec3{ 0, 1, 0 }; }
static Vec3 Forward(void* comp) { void* t = TransformOf(comp); return t ? Ret<Vec3>(Call(cTransform, "get_forward", t)) : Vec3{ 0, 0, 1 }; }

static Array* FindAll(Class* c)
{
    if (!c) return nullptr;
    Object* type = type_get_object(class_get_type(c));
    int inactive = 0, sort = 0;   // FindObjectsInactive.Exclude, FindObjectsSortMode.None
    return (Array*)Call(cObject, "FindObjectsByType", nullptr, { type, &inactive, &sort });
}

static int ListCount(void* list)
{
    if (!list) return 0;
    return Ret<int>(CallOn(list, "get_Count"));
}

static void* NetMgr() { return cNetMgr ? Call(cNetMgr, "get_Singleton", nullptr) : nullptr; }
static uint64_t LocalClient() { void* nm = NetMgr(); return nm ? Ret<uint64_t>(Call(cNetMgr, "get_LocalClientId", nm)) : 0; }

// host and nobody else connected = single player
static bool Solo(bool* crew)
{
    *crew = false;
    void* nm = NetMgr();
    if (!nm || !Ret<bool>(Call(cNetMgr, "get_IsServer", nm))) { *crew = nm && Ret<bool>(Call(cNetMgr, "get_IsClient", nm)); return false; }
    int n = ListCount(Call(cNetMgr, "get_ConnectedClientsIds", nm));
    *crew = n > 1;
    return n <= 1;
}

// leaderboard runs: the game's own developer flag marks a cheated run, it never reaches the online boards
static bool g_tainted;
static void Taint()
{
    if (g_tainted) return;
    g_tainted = true;
    Call(cDev, "ReportDevUse", nullptr, { string_new("EvilDragon's Cheats") });
}

// ---------------- hooks ----------------
static bool g_allowed;

using VoidFn = void(*)(void*, void*);
using BoolFn = bool(*)(void*, void*);
using MulFn = void(*)(void*, float, float, void*);
using KillFn = bool(*)(void*, uint8_t, void*);
static VoidFn oEcoUpdate, oMotorUpdate, oIgnite;
static BoolFn oIgniteSun;
static MulFn oMul;
static KillFn oKill;

static void* g_myMotor;

static void HMul(void* self, float speed, float jump, void* mi)
{
    if (g_allowed && self == g_myMotor) { speed *= g_set.speedMul; jump *= g_set.jumpMul; }
    oMul(self, speed, jump, mi);
}

static bool Mine(Class* c, void* self) { return self && self == Inst(c); }
static void HIgnite(void* self, void* mi) { if (g_allowed && g_set.noBurn && Mine(cFire, self)) return; oIgnite(self, mi); }
static bool HIgniteSun(void* self, void* mi) { if (g_allowed && g_set.noBurn && Mine(cFire, self)) return false; return oIgniteSun(self, mi); }
static bool HKill(void* self, uint8_t cause, void* mi) { if (g_allowed && g_set.noBurn && Mine(cExpo, self)) return false; return oKill(self, cause, mi); }

// jetpack: the fuel is topped up right before and after the game burns it
static void FillJet(void* jp)
{
    static size_t oFuel = Off(cJet, "fuel");
    if (!oFuel) return;
    float burn = Ret<float>(Call(cJet, "get_BurnSeconds", jp), 3.2f);
    if (burn > 0) At<float>(jp, oFuel) = burn;
}
using JetTickFn = void(*)(void*, float, bool, float, bool, void*, void*);
static JetTickFn oJetTick;
static void HJetTick(void* self, float dt, bool grounded, float air, bool held, void* vel, void* mi)
{
    bool fill = g_allowed && g_set.infJetpack;
    if (fill) FillJet(self);
    oJetTick(self, dt, grounded, air, held, vel, mi);
    if (fill) FillJet(self);
}

// ---------------- fly ----------------
static bool g_flyOn;
static void* g_flyCtrl;

static bool KeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static void SetController(void* motor, bool on)
{
    static size_t off = Off(cMotor, "controller");
    void* cc = off ? At<void*>(motor, off) : nullptr;
    if (cc) Call(cCollider, "set_enabled", cc, { &on });
}

static void FlyTick(void* motor)
{
    void* av = Inst(cAvatar);
    void* cam = av ? Call(cAvatar, "get_AimCamera", av) : nullptr;
    void* ct = cam ? TransformOf(cam) : nullptr;
    void* mt = TransformOf(motor);
    if (!ct || !mt) return;
    Vec3 f = Ret<Vec3>(Call(cTransform, "get_forward", ct));
    Vec3 r = Ret<Vec3>(Call(cTransform, "get_right", ct));
    Vec3 u = Ret<Vec3>(Call(cTransform, "get_up", ct));
    Vec3 d{};
    if (!g_menuOpen && GameFocused())
    {
        if (KeyDown('W')) d = d + f;
        if (KeyDown('S')) d = d + f * -1.0f;
        if (KeyDown('D')) d = d + r;
        if (KeyDown('A')) d = d + r * -1.0f;
        if (KeyDown(VK_SPACE)) d = d + u;
        if (KeyDown(VK_CONTROL) || KeyDown('C')) d = d + u * -1.0f;
    }
    float len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (len < 0.001f) return;
    float dt = Ret<float>(Call(cTime, "get_deltaTime", nullptr), 0.016f);
    float speed = 18.0f * g_set.flySpeed * (KeyDown(VK_SHIFT) ? 3.0f : 1.0f);
    Vec3 p = Ret<Vec3>(Call(cTransform, "get_position", mt));
    p = p + d * (speed * dt / len);
    Call(cTransform, "set_position", mt, { &p });
}

static void HMotorUpdate(void* self, void* mi)
{
    if (self == g_myMotor && g_flyOn)
    {
        __try { FlyTick(self); }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
        return;   // the game's own walking / gravity stays off while flying
    }
    oMotorUpdate(self, mi);
}

static bool Hook(Class* c, const char* name, int args, void* detour, void** orig)
{
    void* target = c ? MethodPtr(FindMethod(c, name, args)) : nullptr;
    if (!target) { Log("hook target missing: %s", name); return false; }
    if (MH_CreateHook(target, detour, orig) != MH_OK || MH_EnableHook(target) != MH_OK) { Log("hook failed: %s", name); return false; }
    return true;
}

// ---------------- places ----------------
// The world uses a floating origin: everything moves when you travel far. Positions are kept relative to the sun.
static Vec3 Anchor() { void* s = Inst(cSun, "get_Instance"); return s ? Pos(s) : Vec3{}; }

struct Place { std::string name, group; void* obj; };
static std::vector<Place> g_places;
static Vec3 g_slots[3];
static bool g_slotSet[3];

static std::string RegionName(int r)
{
    Field* f = cLayout ? class_get_field_from_name(cLayout, "Names") : nullptr;
    Array* names = nullptr;
    if (f) field_static_get_value(f, &names);
    if (names && r >= 0 && (size_t)r < names->length)
    {
        std::string n = Utf8((String*)names->items[r]);
        if (!n.empty()) return n;
    }
    return "Region " + std::to_string(r + 1);
}

static void BuildPlaces()
{
    g_places.clear();
    if (Array* a = FindAll(cOutpost))
        for (size_t i = 0; i < a->length && i < 40; i++)
            if (void* o = a->items[i])
            {
                int r = Ret<int>(Call(cOutpost, "get_Region", o), (int)i);
                g_places.push_back({ "Outpost " + RegionName(r), "outposts", o });
            }
    if (Array* a = FindAll(cWell))
        for (size_t i = 0; i < a->length && i < 40; i++)
            if (void* o = a->items[i])
                g_places.push_back({ "Water well " + std::to_string(i + 1), "wells", o });
    if (Array* a = FindAll(cShop))
        for (size_t i = 0; i < a->length && i < 20; i++)
            if (void* o = a->items[i])
                g_places.push_back({ a->length > 1 ? "Shop " + std::to_string(i + 1) : "Shop", "base", o });
    if (void* rt = Inst(cRoulette, "get_Instance")) g_places.push_back({ "Roulette table", "base", rt });
}

static void TeleportTo(Vec3 to)
{
    void* motor = g_myMotor;
    void* mt = TransformOf(motor);
    if (!motor || !mt) return;
    struct Quat { float x, y, z, w; } q = Ret<Quat>(Call(cTransform, "get_rotation", mt), Quat{ 0, 0, 0, 1 });
    Vec3 from = Pos(motor);
    Call(cMotor, "OwnerTeleport", motor, { &to, &q });
    if (Dist(Pos(motor), to) > 3.0f)
    {
        // the game's own teleport did not move us: move the body and its network transform directly
        SetController(motor, false);
        Call(cTransform, "set_position", mt, { &to });
        static size_t oNt = Off(cMotor, "networkTransform");
        if (void* nt = oNt ? At<void*>(motor, oNt) : nullptr)
        {
            Vec3 one{ 1, 1, 1 };
            Call(object_get_class((Object*)nt), "Teleport", nt, { &to, &q, &one });
        }
        if (!g_flyOn) SetController(motor, true);
    }
    Vec3 now = Pos(motor);
    Log("teleport %.0f m -> landed %.1f m from the target", Dist(from, to), Dist(now, to));
}

// ---------------- per frame ----------------
static bool g_cursorFreed, g_gatePushed;
static float g_lastSpeed = 1, g_lastJump = 1, g_lastEarn = -1;
static double g_baseEarn = -1;
static ULONGLONG g_nextView, g_nextPlaces, g_nextWater;

static void CursorFree(bool on)
{
    int mode = on ? 0 : 1;   // CursorLockMode.None / Locked
    bool vis = on;
    Call(cCursor, "set_lockState", nullptr, { &mode });
    Call(cCursor, "set_visible", nullptr, { &vis });
}

static void FillWaterNow()
{
    // water gun: set the tank straight to its capacity (the fraction helper alone did not always fill it)
    if (void* w = Inst(cWater))
    {
        float cap = Ret<float>(Call(cWater, "get_Capacity", w));
        if (cap > 0 && Ret<float>(Call(cWater, "get_TankLiters", w)) < cap - 0.01f)
        {
            Call(cWater, "ServerSetTank", w, { &cap });
            float one = 1.0f;
            if (Ret<float>(Call(cWater, "get_TankLiters", w)) < cap - 0.01f) Call(cWater, "ServerFillFraction", w, { &one });
        }
    }
    // mouth (spit)
    if (void* s = Inst(cSpit))
    {
        float cap = Ret<float>(Call(cSpit, "get_Capacity", s));
        if (cap > 0 && Ret<float>(Call(cSpit, "get_TankLiters", s)) < cap - 0.01f) Call(cSpit, "ServerSetTank", s, { &cap });
    }
    // bladder (pee)
    if (void* p = Inst(cPee))
    {
        float cap = Ret<float>(Call(cPee, "get_Capacity", p));
        if (cap > 0 && Ret<float>(Call(cPee, "get_BladderLiters", p)) < cap - 0.01f) Call(cPee, "ServerSetBladder", p, { &cap });
    }
}

// PlayerMotor has no static Local: take the motor that belongs to us (IsOwner), cached while it lives
static void* LocalMotor()
{
    static void* cached;
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (cached && now < next) return cached;
    next = now + 1000;
    cached = nullptr;
    if (Array* a = FindAll(cMotor))
        for (size_t i = 0; i < a->length; i++)
            if (void* m = a->items[i])
                if (Ret<bool>(Call(cMotor, "get_IsOwner", m))) { cached = m; break; }
    return cached;
}

// ---------------- no cooldowns ----------------
// The waiting times live in the weapon definitions (shared assets) - they are zeroed while the cheat is on and
// put back when it is switched off. The running timers of the player are cleared every frame.
struct DefPatch { void* def; size_t off; float orig; };
static std::vector<DefPatch> g_defPatches;
static bool g_cdOn;

static void CollectDefs(void* eco, std::vector<void*>& defs)
{
    if (Array* guns = (Array*)Call(cEco, "get_Weapons", eco))
        for (size_t i = 0; i < guns->length; i++) if (guns->items[i]) defs.push_back(guns->items[i]);
    if (void* s = Inst(cSpit)) if (void* d = Call(cSpit, "get_Mouth", s)) defs.push_back(d);
    if (void* p = Inst(cPee)) if (void* d = Call(cPee, "get_Definition", p)) defs.push_back(d);
}

static void SetCooldowns(void* eco, bool on)
{
    if (on)
    {
        std::vector<void*> defs;
        CollectDefs(eco, defs);
        struct F { const char* name; float to; };
        static const F kFields[] = { { "pumpCooldown", 0.0f }, { "drumReloadSeconds", 0.01f }, { "waveRecoverySeconds", 0.0f },
                                     { "bombReloadSeconds", 0.01f }, { "surfCooldownSeconds", 0.0f }, { "refillSeconds", 0.05f } };
        for (void* d : defs)
        {
            bool seen = false;
            for (const DefPatch& p : g_defPatches) if (p.def == d) { seen = true; break; }
            if (seen) continue;
            for (const F& f : kFields)
            {
                size_t off = Off(cWeapon, f.name);
                if (!off) continue;
                float& v = At<float>(d, off);
                if (v <= f.to) continue;
                g_defPatches.push_back({ d, off, v });
                v = f.to;
            }
        }
    }
    else
    {
        for (const DefPatch& p : g_defPatches) At<float>(p.def, p.off) = p.orig;
        g_defPatches.clear();
    }
}

static void ClearTimers()
{
    if (void* w = Inst(cWater))
    {
        static size_t a = Off(cWater, "nextShotTime"), b = Off(cWater, "drumReloadUntil"), c = Off(cWater, "waveRecoverUntil"), d = Off(cWater, "drumFired");
        if (a) At<float>(w, a) = 0;
        if (b) At<float>(w, b) = 0;
        if (c) At<float>(w, c) = 0;
        if (d) At<int>(w, d) = 0;
    }
    if (void* s = Inst(cSpit)) { static size_t a = Off(cSpit, "nextShotTime"); if (a) At<float>(s, a) = 0; }
    if (void* p = Inst(cPick)) { static size_t a = Off(cPick, "nextSwingTime"); if (a) At<float>(p, a) = 0; }
    if (void* r = Inst(cRemote)) { static size_t a = Off(cRemote, "commandCooldown"); if (a) At<float>(r, a) = 0; }
    if (void* h = Inst(cBomb))
    {
        static size_t a = Off(cBomb, "netReloadUntil"), b = Off(cBomb, "netReloadLeft");
        double z = 0; float zf = 0;
        if (a) if (void* nv = At<void*>(h, a)) if (Ret<double>(CallOn(nv, "get_Value")) != 0) CallOn(nv, "set_Value", { &z });
        if (b) if (void* nv = At<void*>(h, b)) if (Ret<float>(CallOn(nv, "get_Value")) != 0) CallOn(nv, "set_Value", { &zf });
    }
}

static void Frame(void* eco)
{
    bool crew = false;
    bool allowed = Solo(&crew);
    g_allowed = allowed;
    g_myMotor = LocalMotor();

    std::vector<std::function<void()>> jobs;
    { std::lock_guard<std::mutex> lk(g_qLock); jobs.swap(g_queue); }
    if (allowed) for (auto& j : jobs) { Taint(); j(); }

    // movement: the game sets its own multipliers from the upgrades, our hook scales them
    if (g_myMotor && allowed && (g_set.speedMul != g_lastSpeed || g_set.jumpMul != g_lastJump))
    {
        int ms = 4, jh = 5;   // TeamStat.MoveSpeed / JumpHeight
        float s = Ret<float>(Call(cEco, "Stat", eco, { &ms }), 1.0f), j = Ret<float>(Call(cEco, "Stat", eco, { &jh }), 1.0f);
        if (s <= 0) s = 1;
        if (j <= 0) j = 1;
        Call(cMotor, "SetMovementMultipliers", g_myMotor, { &s, &j });
        g_lastSpeed = g_set.speedMul; g_lastJump = g_set.jumpMul;
        if (g_set.speedMul != 1 || g_set.jumpMul != 1) Taint();
    }
    bool fly = allowed && g_set.fly && g_myMotor;
    if (fly != g_flyOn && g_myMotor)
    {
        SetController(g_myMotor, !fly);
        g_flyOn = fly;
        if (fly) Taint();
    }

    // fuel: jetpack (also refilled inside OwnerTick, see HJetTick) and the water tanks of every vehicle
    if (allowed && g_set.infJetpack)
    {
        if (void* jp = Inst(cJet)) FillJet(jp);
        static ULONGLONG nextVeh;
        if (GetTickCount64() >= nextVeh)
        {
            nextVeh = GetTickCount64() + 300;
            static size_t oTank = Off(cRide, "netTank");
            if (Array* a = oTank ? FindAll(cRide) : nullptr)
                for (size_t i = 0; i < a->length; i++)
                    if (void* v = a->items[i])
                    {
                        float cap = Ret<float>(Call(cRide, "get_TankCapacity", v));
                        void* nv = At<void*>(v, oTank);
                        if (nv && cap > 0 && Ret<float>(CallOn(nv, "get_Value")) < cap - 0.01f) CallOn(nv, "set_Value", { &cap });
                    }
        }
    }

    // no burning / no ash
    if (allowed && g_set.noBurn)
    {
        if (void* f = Inst(cFire)) if (Ret<bool>(Call(cFire, "get_IsBurning", f))) Call(cFire, "ServerExtinguish", f);
        if (void* e = Inst(cExpo)) { float zero = 0; Call(cExpo, "ServerDevSetLevel", e, { &zero }); }
    }

    // cooldowns
    bool cd = allowed && g_set.noCooldown;
    if (cd != g_cdOn) { SetCooldowns(eco, cd); g_cdOn = cd; if (cd) Taint(); }
    if (cd) { static ULONGLONG nextDefs; if (GetTickCount64() >= nextDefs) { nextDefs = GetTickCount64() + 2000; SetCooldowns(eco, true); } ClearTimers(); }

    ULONGLONG now = GetTickCount64();
    if (allowed && g_set.infWater) { FillWaterNow(); Taint(); }

    // money multiplier
    if (g_baseEarn < 0) g_baseEarn = Ret<double>(Call(cEco, "get_EarnMultiplier", eco), 1.0);
    float earn = allowed ? g_set.earnMul : 1.0f;
    if (earn != g_lastEarn)
    {
        double v = earn <= 1.001f ? g_baseEarn : g_baseEarn * earn;
        Call(cEco, "ServerSetEarnMultiplier", eco, { &v });
        g_lastEarn = earn;
        if (earn > 1.001f) Taint();
    }

    // cursor + game input for the menu
    if (g_menuOpen)
    {
        CursorFree(true); g_cursorFreed = true;
        if (!g_gatePushed && cGate) { Call(cGate, "Push", nullptr); g_gatePushed = true; }
    }
    else
    {
        if (g_cursorFreed) { CursorFree(false); g_cursorFreed = false; }
        if (g_gatePushed && cGate) { Call(cGate, "Pop", nullptr); g_gatePushed = false; }
    }

    // view for the menu
    if (now < g_nextView) return;
    g_nextView = now + 300;
    GameView v;
    v.inGame = true;
    v.tick = now;
    v.allowed = allowed;
    v.crew = crew;
    v.money = Ret<double>(Call(cEco, "get_Credits", eco));
    v.earned = Ret<double>(Call(cEco, "get_TotalEarned", eco));
    void* water = Inst(cWater);
    if (water) { v.tank = Ret<float>(Call(cWater, "get_TankLiters", water)); v.tankMax = Ret<float>(Call(cWater, "get_Capacity", water)); }
    if (void* sun = Inst(cSun, "get_Instance")) v.sun = (float)Ret<double>(Call(cSun, "get_ExtinguishedFraction", sun));

    if (Array* ups = (Array*)Call(cEco, "get_Upgrades", eco))
        for (int i = 0; i < (int)ups->length; i++)
        {
            void* d = ups->items[i];
            UpgradeView u;
            if (d)
            {
                static size_t oRet = Off(cUpgrade, "retired"), oMax = Off(cUpgrade, "maxLevel");
                if (oRet && At<bool>(d, oRet)) { u.max = -1; v.upgrades.push_back(u); continue; }   // hidden, keeps the index
                u.name = Name(d, cUpgrade);
                u.desc = Name(d, cUpgrade, "description");
                u.max = oMax ? At<int>(d, oMax) : 0;
            }
            u.level = Ret<int>(Call(cEco, "Level", eco, { &i }));
            if (u.name.empty()) u.name = Name(d, cUpgrade, "id");
            v.upgrades.push_back(u);
        }
    if (Array* guns = (Array*)Call(cEco, "get_Weapons", eco))
        for (int i = 0; i < (int)guns->length; i++)
        {
            void* d = guns->items[i];
            ItemView it;
            static size_t oDev = Off(cWeapon, "devOnly"), oPrice = Off(cWeapon, "price");
            if (d && oDev && At<bool>(d, oDev)) it.price = -1;   // developer gun - hidden
            else if (d) { it.name = Name(d, cWeapon); it.price = Ret<double>(Call(cEco, "GunPrice", eco, { &i }), oPrice ? At<double>(d, oPrice) : 0); }
            it.owned = water && Ret<bool>(Call(cWater, "OwnsGun", water, { &i }));
            v.guns.push_back(it);
        }
    if (Array* pers = (Array*)Call(cEco, "get_PersonalItems", eco))
        for (int i = 0; i < (int)pers->length; i++)
        {
            void* d = pers->items[i];
            ItemView it;
            static size_t oRet = Off(cPersonal, "retired");
            if (!d || (oRet && At<bool>(d, oRet))) it.price = -1;
            else { it.name = Name(d, cPersonal); it.price = Ret<double>(Call(cEco, "PersonalPrice", eco, { &i })); }
            it.owned = Ret<bool>(Call(cEco, "LocalOwnsPersonal", nullptr, { &i }));
            v.personal.push_back(it);
        }
    if (void* b = Inst(cBalloons)) v.balloons = Ret<int>(Call(cBalloons, "get_Count", b));

    Field* fn = cLayout ? class_get_field_from_name(cLayout, "Names") : nullptr;
    Array* names = nullptr;
    if (fn) field_static_get_value(fn, &names);
    for (int r = 0; names && r < (int)names->length && r < 32; r++)
        v.regions.push_back({ RegionName(r), Ret<bool>(Call(cRegions, "IsOpen", nullptr, { &r })) });

    if (now >= g_nextPlaces) { BuildPlaces(); g_nextPlaces = now + 3000; }
    Vec3 me = g_myMotor ? Pos(g_myMotor) : Vec3{};
    for (const Place& p : g_places) v.places.push_back({ p.name, p.group, Dist(me, Pos(p.obj)) });
    for (int i = 0; i < 3; i++) v.slot[i] = g_slotSet[i];
    std::lock_guard<std::mutex> lk(g_viewLock);
    g_view = v;
}

static int SafeFrame(void* eco)
{
    __try { Frame(eco); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}

static void HEcoUpdate(void* self, void* mi)
{
    oEcoUpdate(self, mi);
    if (self != Eco()) return;
    static int fails;
    if (SafeFrame(self) && fails++ < 20) Log("game frame crashed - skipped");
}

// ---------------- init ----------------
void Game_Init()
{
    while (!GetModuleHandleW(L"GameAssembly.dll") || !il2::Load()) Sleep(250);
    while (!(gImg = FindImage("Assembly-CSharp.dll")) || !(gCore = FindImage("UnityEngine.CoreModule.dll"))) Sleep(250);
    while (!(gNet = FindImage("Unity.Netcode.Runtime.dll")) || !(gPhys = FindImage("UnityEngine.PhysicsModule.dll"))) Sleep(250);
    thread_attach(domain_get());
    const char* P = "PutOutTheSun.Player";
    cEco = G("PutOutTheSun.Gameplay", "TeamEconomy");
    cUpgrade = G("PutOutTheSun.Gameplay", "UpgradeDefinition");
    cPersonal = G("PutOutTheSun.Gameplay", "PersonalItemDefinition");
    cWell = G("PutOutTheSun.Gameplay", "WaterWell");
    cSun = G("PutOutTheSun.Gameplay", "SunHeat");
    cWeapon = G("PutOutTheSun.Weapons", "WeaponDefinition");
    cWater = G(P, "PlayerWater"); cMotor = G(P, "PlayerMotor"); cAvatar = G(P, "PlayerAvatar"); cJet = G(P, "PlayerJetpack");
    cFire = G(P, "PlayerFire"); cSpit = G(P, "PlayerSpit"); cPee = G(P, "PlayerPee"); cSling = G(P, "PlayerGravitySling");
    cBalloons = G(P, "PlayerBalloons"); cInv = G(P, "PlayerInventory");
    cRide = G("PutOutTheSun.Vehicles", "RideableVehicle");
    cPick = G(P, "PlayerPickaxe"); cRemote = G(P, "PlayerCapsuleRemote"); cBomb = G(P, "PlayerHBomb");
    cExpo = G("PutOutTheSun.Surface", "SunExposure");
    cIce = G("PutOutTheSun.Ice", "IceChunkField");
    cOutpost = G("PutOutTheSun.Outposts", "OutpostStation");
    cLayout = G("PutOutTheSun.Outposts", "OutpostLayout");
    cRegions = G("PutOutTheSun.Outposts", "WorldRegions");
    cRoulette = G("PutOutTheSun.Casino", "RouletteTable");
    cDev = G("PutOutTheSun.DevConsole", "DevConsoleCommands");
    cShop = G("PutOutTheSun.Interaction", "ShopTerminal");
    cGate = G("PutOutTheSun.Helpers", "InputGate");
    cNetMgr = class_from_name(gNet, "Unity.Netcode", "NetworkManager");
    cObject = class_from_name(gCore, "UnityEngine", "Object");
    cComponent = class_from_name(gCore, "UnityEngine", "Component");
    cTransform = class_from_name(gCore, "UnityEngine", "Transform");
    cCursor = class_from_name(gCore, "UnityEngine", "Cursor");
    cTime = class_from_name(gCore, "UnityEngine", "Time");
    cCollider = class_from_name(gPhys, "UnityEngine", "Collider");
    if (!cEco || !cMotor || !cWater || !cNetMgr || !cObject || !cTransform) { Log("game classes not found - wrong game version?"); return; }
    Hook(cEco, "Update", 0, (void*)HEcoUpdate, (void**)&oEcoUpdate);
    Hook(cMotor, "Update", 0, (void*)HMotorUpdate, (void**)&oMotorUpdate);
    Hook(cMotor, "SetMovementMultipliers", 2, (void*)HMul, (void**)&oMul);
    Hook(cJet, "OwnerTick", 5, (void*)HJetTick, (void**)&oJetTick);
    Hook(cFire, "ServerIgnite", 0, (void*)HIgnite, (void**)&oIgnite);
    Hook(cFire, "ServerIgniteFromSun", 0, (void*)HIgniteSun, (void**)&oIgniteSun);
    Hook(cExpo, "ServerKill", 1, (void*)HKill, (void**)&oKill);
    Log("game hooks ready");
}

// ---------------- actions (queued, run on the game thread) ----------------
void Game_AddMoney(double amount)
{
    RunOnGame([=] {
        void* e = Eco();
        if (!e) return;
        double now = Ret<double>(Call(cEco, "get_Credits", e)), earned = Ret<double>(Call(cEco, "get_TotalEarned", e));
        double after = now + amount;
        if (after < 0) after = 0;
        Call(cEco, "ServerSetCredits", e, { &after, &earned });
        double got = Ret<double>(Call(cEco, "get_Credits", e));
        if (fabs(got - now) < 0.001 && fabs(amount) > 0.001) { Result("The game did not take the money", true); return; }
        Result((got >= now ? "Added " : "Removed ") + Money((long long)fabs(got - now)));
    });
}

static bool UpgradeOnce(void* e, int i, int mode)
{
    int before = Ret<int>(Call(cEco, "Level", e, { &i }));
    if (Ret<bool>(Call(cEco, "IsMaxed", e, { &i }))) return false;
    if (mode == 1) Call(cEco, "ServerDevMaxUpgrade", e, { &i });
    else { int lvl = before + 1; Call(cEco, "ServerWriteLevel", e, { &i, &lvl }); }
    Call(cEco, "NotifyShopChanged", e);
    return Ret<int>(Call(cEco, "Level", e, { &i })) > before;
}

void Game_Upgrade(int index, int mode)
{
    RunOnGame([=] {
        void* e = Eco();
        if (!e) return;
        Array* ups = (Array*)Call(cEco, "get_Upgrades", e);
        if (!ups) return;
        if (index >= 0)
        {
            if (index >= (int)ups->length) return;
            std::string n = Name(ups->items[index], cUpgrade);
            bool ok = UpgradeOnce(e, index, mode);
            Result(ok ? (mode == 1 ? n + " maxed" : n + " +1 level") : n + " is already maxed", !ok);
            return;
        }
        int done = 0;
        static size_t oRet = Off(cUpgrade, "retired");
        for (int i = 0; i < (int)ups->length; i++)
        {
            void* d = ups->items[i];
            if (!d || (oRet && At<bool>(d, oRet))) continue;
            if (UpgradeOnce(e, i, 1)) done++;
        }
        Result(done ? "Maxed " + std::to_string(done) + " upgrades" : "Everything is already maxed");
    });
}

void Game_GiveGun(int index)
{
    RunOnGame([=] {
        void* w = Inst(cWater);
        void* e = Eco();
        Array* guns = e ? (Array*)Call(cEco, "get_Weapons", e) : nullptr;
        if (!w || !guns) { Result("Your player is not ready yet", true); return; }
        static size_t oDev = Off(cWeapon, "devOnly");
        int given = 0;
        for (int i = 0; i < (int)guns->length; i++)
        {
            if (index >= 0 && i != index) continue;
            void* d = guns->items[i];
            if (!d || (index < 0 && oDev && At<bool>(d, oDev))) continue;
            if (Ret<bool>(Call(cWater, "OwnsGun", w, { &i }))) continue;
            Call(cWater, "ServerGiveGun", w, { &i });
            if (!Ret<bool>(Call(cWater, "OwnsGun", w, { &i })) && i < 31)
            {
                // fallback: write the owned-guns bit mask directly
                static size_t oMask = Off(cWater, "netGunMask");
                if (void* nv = oMask ? At<void*>(w, oMask) : nullptr)
                {
                    int mask = Ret<int>(CallOn(nv, "get_Value")) | (1 << i);
                    CallOn(nv, "set_Value", { &mask });
                }
            }
            if (Ret<bool>(Call(cWater, "OwnsGun", w, { &i }))) given++;
            else Log("gun %d could not be given", i);
        }
        if (index >= 0)
        {
            bool had = Ret<bool>(Call(cWater, "OwnsGun", w, { (void*)&index })) && !given;
            std::string n = Name(guns->items[index], cWeapon);
            Result(given ? "Got " + n : had ? "You already have " + n : "The game would not hand out " + n, !given);
        }
        else Result(given ? "Got " + std::to_string(given) + " water guns" : "You already have every gun", !given);
    });
}

// Personal items are bought through the game's own shop. The price is paid for you and your money stays.
void Game_GivePersonal(int index)
{
    RunOnGame([=] {
        void* e = Eco();
        if (!e) return;
        int i = index;
        if (Ret<bool>(Call(cEco, "LocalOwnsPersonal", nullptr, { &i }))) { Result("You already have it", true); return; }
        double money = Ret<double>(Call(cEco, "get_Credits", e)), earned = Ret<double>(Call(cEco, "get_TotalEarned", e));
        double price = Ret<double>(Call(cEco, "PersonalPrice", e, { &i }));
        double rich = money + price + 10;
        Call(cEco, "ServerSetCredits", e, { &rich, &earned });
        double seen = -1;
        uint8_t rpc[64] = {};
        Call(cEco, "RequestBuyPersonalRpc", e, { &i, &seen, rpc });
        Call(cEco, "ServerSetCredits", e, { &money, &earned });
        // fallback for the two items the player owns directly
        if (!Ret<bool>(Call(cEco, "LocalOwnsPersonal", nullptr, { &i })))
        {
            bool yes = true;
            if (i == 1) if (void* s = Inst(cSling)) Call(cSling, "ServerSetOwned", s, { &yes });
            if (i == 2) if (void* p = Inst(cPee)) Call(cPee, "ServerSetOwned", p, { &yes });
        }
        Array* list = (Array*)Call(cEco, "get_PersonalItems", e);
        std::string n = list && i < (int)list->length ? Name(list->items[i], cPersonal) : "Item";
        bool ok = Ret<bool>(Call(cEco, "LocalOwnsPersonal", nullptr, { &i }));
        Result(ok ? "Got " + n : "The shop would not hand out " + n, !ok);
    });
}

void Game_FillWater()
{
    RunOnGame([] { FillWaterNow(); Result("Water, spit and pee filled"); });
}

static Vec3 InFront(float metres)
{
    void* av = Inst(cAvatar);
    void* cam = av ? Call(cAvatar, "get_AimCamera", av) : nullptr;
    void* src = cam ? cam : g_myMotor;
    Vec3 f = Forward(src);
    return Pos(src) + f * metres;
}

void Game_SpawnIce(int count)
{
    RunOnGame([=] {
        void* field = Inst(cIce, "get_Instance");
        if (!field) { Result("No ice in this area", true); return; }
        Vec3 up = Up(g_myMotor);
        int made = 0;
        for (int i = 0; i < count; i++)
        {
            Vec3 from = InFront(2.5f) + up * (0.4f + 0.3f * (i % 4));
            Vec3 vel = up * 1.5f;
            bool evict = true;
            int slot = Ret<int>(Call(cIce, "ServerSpawn", field, { &from, &vel, &evict }), -1);
            if (slot >= 0) made++;
        }
        if (made) Result(std::to_string(made) + (made == 1 ? " ice chunk" : " ice chunks") + " in front of you");
        else Result("The game would not spawn ice here", true);
    });
}

void Game_SpawnOrb()
{
    RunOnGame([] {
        void* field = Inst(cIce, "get_Instance");
        if (!field) { Result("No ice in this area", true); return; }
        uint64_t me = LocalClient();
        Vec3 from = InFront(1.5f), vel{};
        bool dropped = false;
        bool ok = Ret<bool>(Call(cIce, "ServerGrantOrb", field, { &me, &from, &vel, &dropped }));
        Result(ok ? (dropped ? "Ice orb dropped in front of you (pockets full)" : "Ice orb in your pocket") : "No free pocket for an ice orb", !ok);
    });
}

void Game_AddBalloons(int count)
{
    RunOnGame([=] {
        void* b = Inst(cBalloons);
        if (!b) { Result("Your player is not ready yet", true); return; }
        int n = count;
        int added = Ret<int>(Call(cBalloons, "ServerAdd", b, { &n }));
        Result(added > 0 ? "+" + std::to_string(added) + " water balloons" : "Your balloon bag is full", added <= 0);
    });
}

void Game_SunOut(double percent)
{
    RunOnGame([=] {
        uint64_t me = LocalClient();
        double p = percent;
        Call(cDev, "RunSunOut", nullptr, { &me, &p });
        void* sun = Inst(cSun, "get_Instance");
        double now = sun ? Ret<double>(Call(cSun, "get_ExtinguishedFraction", sun)) : 0;
        char b[96]; snprintf(b, sizeof b, "The sun is %.0f%% out", now * 100);
        Result(b);
    });
}

void Game_OpenRegion(int region, bool finish)
{
    RunOnGame([=] {
        uint64_t me = LocalClient();
        int r = region;
        Call(cDev, finish ? "RunOutpostDone" : "RunOutpost", nullptr, { &me, &r });
        Result((finish ? "Finished " : "Opened ") + RegionName(region));
    });
}

void Game_FillWells()
{
    RunOnGame([] {
        Array* a = FindAll(cWell);
        static size_t oStored = Off(cWell, "netStored");
        int n = 0;
        for (size_t i = 0; a && i < a->length; i++)
        {
            void* w = a->items[i];
            if (!w || !oStored) continue;
            float cap = Ret<float>(Call(cWell, "get_Capacity", w));
            if (void* nv = At<void*>(w, oStored)) { CallOn(nv, "set_Value", { &cap }); n++; }
        }
        Result(n ? "Filled " + std::to_string(n) + " water wells" : "No water wells found", !n);
    });
}

void Game_Teleport(int place)
{
    RunOnGame([=] {
        if (place < 0 || place >= (int)g_places.size()) return;
        if (!g_myMotor) { Result("Your player is not ready yet", true); return; }
        const Place& p = g_places[place];
        Vec3 at = Pos(p.obj) + Up(p.obj) * 2.0f;
        TeleportTo(at);
        Result("Teleported to " + p.name);
    });
}

void Game_SavePos(int slot)
{
    RunOnGame([=] {
        if (!g_myMotor) return;
        Vec3 a = Anchor(), p = Pos(g_myMotor) + Up(g_myMotor) * 0.3f;
        g_slots[slot] = { p.x - a.x, p.y - a.y, p.z - a.z };
        g_slotSet[slot] = true;
        Result("Position " + std::to_string(slot + 1) + " saved");
    });
}

void Game_LoadPos(int slot)
{
    RunOnGame([=] {
        if (!g_slotSet[slot] || !g_myMotor) return;
        TeleportTo(Anchor() + g_slots[slot]);
        Result("Teleported to position " + std::to_string(slot + 1));
    });
}
