// EvilDragon's Cheats - Put Out The Sun
#pragma once
#include "ed_ui.h"

// ---------------- settings (written by the menu, read by the game thread) ----------------
struct Settings
{
    // player
    float speedMul = 1.0f;
    float jumpMul = 1.0f;
    bool  fly = false;
    float flySpeed = 1.0f;
    bool  infJetpack = false;
    bool  noBurn = false;
    // water
    bool  infWater = false;
    bool  noCooldown = false;
    // money
    int   moneyIndex = 1;
    float earnMul = 1.0f;
    // menu
    std::string theme = "Dragon";
    int   keyMenu = VK_F1;
    int   keyMoney = VK_F2;
    int   keyFly = VK_F3;
    int   keyWater = VK_F4;
    bool  saveSettings = false;
};

// ---------------- state (written by the game thread, shown by the menu) ----------------
struct UpgradeView { std::string name, desc; int level = 0, max = 0; };
struct ItemView { std::string name; double price = 0; bool owned = false; };
struct PlaceView { std::string name, group; double dist = 0; };
struct RegionView { std::string name; bool open = false; };

struct GameView
{
    bool inGame = false;
    bool allowed = false;
    bool crew = false;
    ULONGLONG tick = 0;
    double money = 0, earned = 0;
    float tank = 0, tankMax = 0;
    float sun = 0;   // 0..1 how much is put out
    std::vector<UpgradeView> upgrades;
    std::vector<ItemView> guns, personal;
    std::vector<PlaceView> places;
    std::vector<RegionView> regions;
    int balloons = 0;
    bool slot[3] = {};
};

extern Settings g_set;
extern GameView g_view;
extern std::mutex g_viewLock;

void RunOnGame(std::function<void()> fn);

// game.cpp
void Game_AddMoney(double amount);
void Game_Upgrade(int index, int mode);   // mode 0 = +1 level, 1 = max; index -1 = max everything
void Game_GiveGun(int index);             // -1 = every gun
void Game_GivePersonal(int index);
void Game_FillWater();
void Game_SpawnIce(int count);
void Game_SpawnOrb();
void Game_AddBalloons(int count);
void Game_SunOut(double percent);
void Game_OpenRegion(int region, bool finish);
void Game_FillWells();
void Game_Teleport(int place);
void Game_SavePos(int slot);
void Game_LoadPos(int slot);

// menu.cpp
void Menu_SaveSettings();
