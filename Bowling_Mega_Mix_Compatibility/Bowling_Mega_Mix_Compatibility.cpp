/*
 * Bowling Mega Mix - Raylib C++ Port
 * 
 * Copyright (C) 2026 Daniel Hanrahan Tools and Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "raylib.h"
#include <cmath>
#include <cstring>
#include <cstdio>

#ifdef ENABLE_LUA_MODS
#include "lua542Linux/include/lua.hpp" 
#endif

// =====================
// CONSTANTS & MODES
// =====================
#define SCREEN_WIDTH 240
#define SCREEN_HEIGHT 136
#define MAX_PINS 10
#define MAX_MODES 6
#define SPRITE_SIZE 8
#define BALL_RADIUS 6
#define PIN_RADIUS 4

enum ModeType { MODE_NORMAL, MODE_TEXAS, MODE_FIVE };

struct BowlingMode {
    const char* name;
    int pins;
    ModeType type;
    int rolls_per_frame;
};

static const BowlingMode MODES[MAX_MODES] = {
    {"10 PIN",      10, MODE_NORMAL, 2},
    {"DUCKPIN",     10, MODE_NORMAL, 3},
    {"CANDLEPIN",   10, MODE_NORMAL, 3},
    {"HOLY 9 PIN",   9, MODE_NORMAL, 1},
    {"TEXAS 9 PIN",  9, MODE_TEXAS,  2},
    {"5 PIN",        5, MODE_FIVE,   3}
};

struct PinPosition { int x; int y; };
static const PinPosition PIN_LAYOUT_10[10] = { {11,1}, {13,1}, {15,1}, {17,1}, {12,2}, {14,2}, {16,2}, {13,3}, {15,3}, {14,4} };
static const PinPosition PIN_LAYOUT_9[9]   = { {14,1}, {13,2}, {12,3}, {13,4}, {14,3}, {14,5}, {15,4}, {16,3}, {15,2} };
static const PinPosition PIN_LAYOUT_5[5]   = { {14,3}, {13,2}, {15,2}, {12,1}, {16,1} };
static const int FIVE_PIN_VALUES[5] = {5, 3, 3, 2, 2};
#define TEXAS_RED_PIN_INDEX 4

struct GameState {
    int current_mode;
    int frame;
    int roll;
    float ball_x;
    float ball_y;
    bool ball_moving;
    float ball_speed;
    bool pins[MAX_PINS];
    int pins_left;
    int frame_score;
    bool show_title;
};

// =====================
// LUA BRIDGE
// =====================
#ifdef ENABLE_LUA_MODS
static lua_State* L = nullptr;
static bool lua_mod_loaded = false;

void init_lua_mod() {
    L = luaL_newstate();
    if (!L) return;
    luaL_openlibs(L);
    if (luaL_dofile(L, "Bowling_Mega_Mix_Compatibility_Mod/Bowling_Mega_Mix_Compatibility_Mod.lua") == LUA_OK) {
        lua_mod_loaded = true;
        printf("SYSTEM: Lua mod loaded successfully\n");
    } else {
        printf("SYSTEM: Lua Error: %s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
    }
}

void lua_on_update(int mode_index) {
    if (!lua_mod_loaded) return;
    lua_getglobal(L, "on_update");
    if (lua_isfunction(L, -1)) {
        lua_pushinteger(L, mode_index);
        lua_pcall(L, 1, 0, 0);
    } else lua_pop(L, 1);
}

void lua_on_ball_launched(int mode_index, int roll) {
    if (!lua_mod_loaded) return;
    lua_getglobal(L, "on_ball_launched");
    if (lua_isfunction(L, -1)) {
        lua_pushinteger(L, mode_index);
        lua_pushinteger(L, roll);
        lua_pcall(L, 2, 0, 0);
    } else lua_pop(L, 1);
}

void lua_on_frame_scored(int mode_index, int frame, int score) {
    if (!lua_mod_loaded) return;
    lua_getglobal(L, "on_frame_scored");
    if (lua_isfunction(L, -1)) {
        lua_pushinteger(L, mode_index);
        lua_pushinteger(L, frame);
        lua_pushinteger(L, score);
        lua_pcall(L, 3, 0, 0);
    } else lua_pop(L, 1);
}
#else
void init_lua_mod() {}
void lua_on_update(int m) {}
void lua_on_ball_launched(int m, int r) {}
void lua_on_frame_scored(int m, int f, int s) {}
#endif

// =====================
// GAME LOGIC
// =====================
void init_pins(GameState* state) {
    const BowlingMode& mode = MODES[state->current_mode];
    for (int i = 0; i < mode.pins; i++) state->pins[i] = true;
    for (int i = mode.pins; i < MAX_PINS; i++) state->pins[i] = false;
    state->pins_left = mode.pins;
}

void reset_frame(GameState* state) {
    lua_on_frame_scored(state->current_mode, state->frame, state->frame_score);
    state->frame++;
    state->roll = 1;
    state->frame_score = 0;
    init_pins(state);
    state->ball_moving = false;
    state->ball_y = 120;
}

const PinPosition* get_pin_layout(int mode_index, int* out_count) {
    if (mode_index <= 2) { *out_count = 10; return PIN_LAYOUT_10; }
    if (mode_index <= 4) { *out_count = 9; return PIN_LAYOUT_9; }
    *out_count = 5; return PIN_LAYOUT_5;
}

void update_ball(GameState* state) {
    if (!state->ball_moving) return;
    state->ball_y -= state->ball_speed;
    int pc; const PinPosition* layout = get_pin_layout(state->current_mode, &pc);
    for (int i = 0; i < pc; i++) {
        if (state->pins[i]) {
            if (CheckCollisionCircles({state->ball_x, state->ball_y}, BALL_RADIUS, {(float)layout[i].x*8, (float)layout[i].y*8}, PIN_RADIUS)) {
                state->pins[i] = false;
                state->frame_score += (MODES[state->current_mode].type == MODE_FIVE) ? FIVE_PIN_VALUES[i] : 1;
            }
        }
    }
    if (state->ball_y < 10) {
        int rem = 0; for (int i=0; i<pc; i++) if (state->pins[i]) rem++;
        state->pins_left = rem;
        state->roll++; state->ball_moving = false; state->ball_y = 120;
        if (state->roll > MODES[state->current_mode].rolls_per_frame) reset_frame(state);
    }
}

// =====================
// RENDERING
// =====================
void draw_title() {
    ClearBackground(BLACK);
    const char* lines[] = {
        "Copyright (C) 2026 Daniel", "Hanrahan Tools and Games",
        "SPDX-License-Identifier: GPL-3.0-or-later", "",
        "Information just about the stuff in this", "software not covered by the GNU General",
        "Public License version 3: This work is", "licensed under Attribution-ShareAlike 4.0",
        "International", "", "PRESS Z TO START"
    };
    for (int i = 0; i < 11; i++) DrawText(lines[i], 5, 10 + (i * 10), 10, RAYWHITE);
}

void draw_ui(const GameState* state) {
    char buf[32];
    snprintf(buf, 32, "MODE: %s", MODES[state->current_mode].name); DrawText(buf, 5, 10, 10, RAYWHITE);
    snprintf(buf, 32, "FRAME: %d", state->frame); DrawText(buf, 5, 20, 10, RAYWHITE);
    snprintf(buf, 32, "ROLL: %d", state->roll); DrawText(buf, 5, 30, 10, RAYWHITE);
    snprintf(buf, 32, "PINS: %d", state->pins_left); DrawText(buf, 5, 40, 10, RAYWHITE);
    snprintf(buf, 32, "SCORE: %d", state->frame_score); DrawText(buf, 5, 50, 10, RAYWHITE);
    DrawText("TABULATE MANUALLY", 5, 120, 10, RAYWHITE);
}

int main() {
    InitWindow(SCREEN_WIDTH * 3, SCREEN_HEIGHT * 3, "Bowling Mega Mix Compatibility");
    SetTargetFPS(60);
    init_lua_mod();

    Texture2D sprites = LoadTexture("assets/sprites.png");
    Texture2D tiles = LoadTexture("assets/tiles.png");
    RenderTexture2D target = LoadRenderTexture(SCREEN_WIDTH, SCREEN_HEIGHT);

    GameState state = {0};
    state.ball_x = 112; state.ball_y = 120; state.ball_speed = 2.0f; state.show_title = true;
    init_pins(&state);
    int last_mode = -1;

    while (!WindowShouldClose()) {
        if (state.show_title) {
            if (IsKeyPressed(KEY_Z)) { state.show_title = false; lua_on_update(state.current_mode); }
        } else {
            if (state.current_mode != last_mode) { lua_on_update(state.current_mode); last_mode = state.current_mode; }
            if (!state.ball_moving) {
                if (IsKeyDown(KEY_LEFT) && state.ball_x > 85) state.ball_x -= 2;
                if (IsKeyDown(KEY_RIGHT) && state.ball_x < 155) state.ball_x += 2;
                if (IsKeyPressed(KEY_Z)) { state.ball_moving = true; lua_on_ball_launched(state.current_mode, state.roll); }
            }
            if (IsKeyPressed(KEY_X)) { state.current_mode = (state.current_mode + 1) % MAX_MODES; state.frame = 1; state.roll = 1; init_pins(&state); }
            update_ball(&state);
        }

        BeginTextureMode(target);
            ClearBackground(BLACK);
            if (state.show_title) draw_title();
            else {
                for (int y=0; y<SCREEN_HEIGHT; y+=8) for (int x=80; x<160; x+=8) DrawTextureRec(tiles, {8,0,8,8}, {(float)x,(float)y}, WHITE);
                int pc; const PinPosition* l = get_pin_layout(state.current_mode, &pc);
                for (int i=0; i<pc; i++) if (state.pins[i]) {
                    int idx = (state.current_mode == 2) ? 2 : (state.current_mode == 1 ? 3 : (state.current_mode == 3 ? 7 : 0));
                    if (state.current_mode == 4 && i == TEXAS_RED_PIN_INDEX) idx = 1;
                    DrawTextureRec(sprites, {(float)idx*8, 0, 8, 8}, {(float)l[i].x*8-4, (float)l[i].y*8-4}, WHITE);
                }
                int bIdx;
                if (state.current_mode == 5) {
                    bIdx = 5; // 5 Pin uses Sprite 5
                } else if (state.current_mode == 2) {
                    bIdx = 6; // Candlepin uses Sprite 6
                } else if (state.current_mode == 1 || state.current_mode == 3) {
                    bIdx = 5; // Duckpin/Holy 9 use Sprite 5
                } else {
                    bIdx = 4; // Everything else uses Sprite 4
                }
                DrawTextureRec(sprites, {(float)bIdx*8,0,8,8}, {state.ball_x-4, state.ball_y-4}, WHITE);
                draw_ui(&state);
            }
        EndTextureMode();

        BeginDrawing();
            DrawTexturePro(target.texture, {0,0,(float)SCREEN_WIDTH, (float)-SCREEN_HEIGHT}, {0,0,(float)SCREEN_WIDTH*3, (float)SCREEN_HEIGHT*3}, {0,0}, 0, WHITE);
        EndDrawing();
    }
    UnloadTexture(sprites); UnloadTexture(tiles); UnloadRenderTexture(target); CloseWindow();
    return 0;
}
