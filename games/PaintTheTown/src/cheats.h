// EvilDragon's Cheats - Paint the Town
#pragma once
#include "ed_ui.h"

// ---------------- settings (written by the menu, read by the game thread) ----------------
struct Settings
{
    // player
    float speedMul = 1.0f;
    bool  fly = false;
    float flySpeed = 12.0f;
    bool  infJetpack = false;
    // paint
    bool  infPaint = false;
    // money
    int   moneyIndex = 1;
    // menu
    std::string theme = "Dragon";
    int   keyMenu = VK_F1;
    int   keyMoney = VK_F2;
    int   keyFly = VK_F3;
    bool  saveSettings = false;
};

// ---------------- state (written by the game thread, shown by the menu) ----------------
struct NodeView { std::string name, kind; int rank = 0, max = 0; };
struct ToolView { std::string name; bool owned = false, equipped = false; };
struct AreaView { std::string name; double pct = 0, goal = 0; bool unlocked = false; };
struct PlaceView { std::string name, group; double dist = 0; };

struct GameView
{
    bool inGame = false;
    bool allowed = false;
    double coins = 0;
    double paintFrac = 0;
    int drones = 0;
    double city = 0;
    std::vector<NodeView> nodes;
    std::vector<ToolView> tools;
    std::vector<AreaView> areas;
    std::vector<PlaceView> places;
    bool slot[3] = {};
};

extern Settings g_set;
extern GameView g_view;
extern std::mutex g_viewLock;

void RunOnGame(std::function<void()> fn);

// game.cpp
void Game_AddCoins(double amount);
void Game_BuyNode(int index);      // -1 = max the whole tree
void Game_GiveTool(int index);     // -1 = every tool
void Game_EquipTool(int index);
void Game_AddDrones(int n);
void Game_RefillPaint();
void Game_PaintArea(int index);    // fill an area's progress to its goal
void Game_Teleport(int place);
void Game_SavePos(int slot);
void Game_LoadPos(int slot);

// menu.cpp
void Menu_SaveSettings();
