// Rampok Bank Fleeca (V2) - mod terpisah untuk LuvHub (cara panggil native sama dengan LSPatrol)
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);
static CallNative g_call = nullptr;

static uint64_t A(int v)   { return (uint64_t)(int64_t)v; }
static uint64_t F(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
static uint64_t S(const char* s) { return (uint64_t)(uintptr_t)s; }

template <typename... T>
static int native(const char* name, T... args) {
    const uint64_t in[] = { args..., 0 };
    uint64_t out[8] = {0};
    if (!g_call || !g_call(name, in, (int)sizeof...(args), out)) return 0;
    return (int)out[0];
}

static void text(const char* s, float x, float y) {
    native("SET_TEXT_FONT", A(0));
    native("SET_TEXT_SCALE", F(0.0f), F(0.4f));
    native("SET_TEXT_COLOUR", A(255), A(255), A(255), A(255));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

struct Bank { float x, y, z; };
static const Bank kBank[6] = {
    {149.9f, -1040.6f, 29.4f},    // Legion Square
    {314.2f, -279.0f, 54.2f},     // Alta
    {-351.0f, -49.8f, 49.0f},     // Burton
    {-1212.9f, -330.8f, 37.8f},   // Rockford Hills
    {-2962.6f, 482.9f, 15.7f},    // Great Ocean Hwy
    {1175.0f, 2706.6f, 38.1f},    // Route 68
};

enum Stage { IDLE, THREATEN, GRAB_WAIT, GRABBING, ESCAPE };
static Stage g_stage = IDLE;
static int g_blip[6], g_bank = -1, g_lastBank = -1;
static int g_teller = 0, g_ms = 0, g_loot = 0, g_total = 0, g_bags = 0, g_last = 0;

static bool nearBank(int me, int i, float r) {
    return native("IS_ENTITY_AT_COORD", A(me), F(kBank[i].x), F(kBank[i].y), F(kBank[i].z),
                  F(r), F(r), F(6.0f), A(0), A(1), A(0));
}

static void makeBlips() {
    for (int i = 0; i < 6; i++) {
        // buat ulang kalau blip belum ada atau sudah hilang dari game
        if (!g_blip[i] || !(native("DOES_BLIP_EXIST", A(g_blip[i])) & 0xFF))
            g_blip[i] = native("ADD_BLIP_FOR_COORD", F(kBank[i].x), F(kBank[i].y), F(kBank[i].z));
        if (!g_blip[i]) continue;
        // pasang ulang ikon tiap tick
        native("SET_BLIP_SPRITE", A(g_blip[i]), A(108));      // ikon $
        native("SET_BLIP_COLOUR", A(g_blip[i]), A(2));        // hijau
        native("SET_BLIP_SCALE", A(g_blip[i]), F(0.9f));
    }
}

// Teks status + waypoint ke bank terdekat, supaya ketahuan mod-nya jalan atau tidak
static bool g_marked = false;
static int g_labelMs = 10000;

// Tulisan status: kecil, di kanan bawah, hilang sendiri setelah 10 detik
static void small(const char* s, float x, float y) {
    native("SET_TEXT_FONT", A(0));
    native("SET_TEXT_SCALE", F(0.0f), F(0.26f));
    native("SET_TEXT_COLOUR", A(255), A(255), A(255), A(200));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}


static void status(int me) {
    int n = 0;
    for (int i = 0; i < 6; i++) n += g_blip[i] != 0;
    char buf[64];
    snprintf(buf, sizeof(buf), "RAMPOK V2 - BANK: %d/6 - IKON: %d", n,
             g_blip[0] ? native("GET_BLIP_SPRITE", A(g_blip[0])) : -1);
    if (g_labelMs > 0) small(buf, 0.75f, 0.905f);
    if (g_marked) return;

    const uint64_t in[] = { A(me), F(0.0f), F(0.0f), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return;
    float x, y;
    memcpy(&x, &out[0], 4);
    memcpy(&y, &out[1], 4);
    int best = 0;
    float bestD = 1e12f;
    for (int i = 0; i < 6; i++) {
        float d = (kBank[i].x - x) * (kBank[i].x - x) + (kBank[i].y - y) * (kBank[i].y - y);
        if (d < bestD) { bestD = d; best = i; }
    }
    native("SET_NEW_WAYPOINT", F(kBank[best].x), F(kBank[best].y));
    g_marked = true;
}

static void releaseTeller() {
    if (g_teller && native("DOES_ENTITY_EXIST", A(g_teller))) {
        native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_teller), A(0));
        native("SET_PED_AS_NO_LONGER_NEEDED", S((const char*)&g_teller));
    }
    g_teller = 0;
}

static void reset() {
    releaseTeller();
    if (g_stage == GRABBING) native("CLEAR_PED_TASKS", A(native("PLAYER_PED_ID")));
    g_stage = IDLE;
    g_ms = g_loot = g_bags = 0;
    g_bank = -1;
}

static void wantedStars(int player) {
    if (native("GET_PLAYER_WANTED_LEVEL", A(player)) >= 3) return;
    native("SET_PLAYER_WANTED_LEVEL", A(player), A(3), A(0));
    native("SET_PLAYER_WANTED_LEVEL_NOW", A(player), A(0));
}

static void money(const char* format, int v, float x, float y) {
    char buf[64];
    snprintf(buf, sizeof(buf), format, v);
    text(buf, x, y);
}

static void rob(int dt) {
    int me = native("PLAYER_PED_ID");
    int player = native("PLAYER_ID");
    makeBlips();
    status(me);
    if (g_labelMs > 0) g_labelMs -= dt;

    if (native("IS_PED_DEAD_OR_DYING", A(me), A(1))) { reset(); return; }
    if (g_total > 0) money("TOTAL AMAN: $%d", g_total, 0.42f, 0.08f);

    if (g_stage == ESCAPE) {
        money("BAWA KABUR $%d - HILANGKAN BINTANG!", g_loot, 0.33f, 0.12f);
        g_ms += dt;
        if (g_ms >= 10000 && native("GET_PLAYER_WANTED_LEVEL", A(player)) == 0) {
            g_total += g_loot;
            reset();
        }
        return;
    }

    if (g_stage == IDLE) {
        int bank = -1;
        for (int i = 0; i < 6; i++) if (nearBank(me, i, 15.0f)) bank = i;
        if (bank < 0) return;
        if (bank == g_lastBank) { text("BANK INI BARU DIRAMPOK, CARI YANG LAIN", 0.32f, 0.77f); return; }
        text("TODONG TELLER / ORANG DI BANK", 0.37f, 0.77f);

        int ped = 0;
        if (!native("IS_PED_ARMED", A(me), A(4))
            || !native("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", A(player), S((const char*)&ped))
            || !ped || ped == me || !native("IS_ENTITY_A_PED", A(ped))
            || native("IS_PED_DEAD_OR_DYING", A(ped), A(1))
            || native("IS_PED_IN_ANY_VEHICLE", A(ped), A(0))) return;
        g_bank = bank;
        g_teller = ped;
        g_ms = 0;
        g_stage = THREATEN;
        native("SET_ENTITY_AS_MISSION_ENTITY", A(ped), A(1), A(1));
        native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(ped), A(1));
        native("SET_PED_FLEE_ATTRIBUTES", A(ped), A(0), A(0));
        native("TASK_HANDS_UP", A(ped), A(60000), A(me), A(-1), A(0));
        return;
    }

    if (!nearBank(me, g_bank, 25.0f)) {        // pergi sebelum selesai
        if (g_loot > 0) { releaseTeller(); native("CLEAR_PED_TASKS", A(me)); g_lastBank = g_bank; g_stage = ESCAPE; g_ms = 0; }
        else reset();
        return;
    }

    if (g_stage == THREATEN) {
        if (!native("IS_PLAYER_FREE_AIMING", A(player)) || !native("DOES_ENTITY_EXIST", A(g_teller))
            || native("IS_PED_DEAD_OR_DYING", A(g_teller), A(1))) { reset(); return; }
        g_ms += dt;
        money("ANCAM TERUS... %d%%", g_ms >= 4000 ? 100 : g_ms / 40, 0.42f, 0.77f);
        if (g_ms >= 4000) { g_stage = GRAB_WAIT; wantedStars(player); }
        return;
    }

    money("ISI TAS: $%d", g_loot, 0.43f, 0.12f);

    if (g_stage == GRAB_WAIT) {
        native("DISABLE_CONTROL_ACTION", A(0), A(36), A(1));
        text("TEKAN STEALTH = AMBIL DUIT", 0.38f, 0.77f);
        if (!native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(36))) return;
        native("SET_CURRENT_PED_WEAPON", A(me), A(native("GET_HASH_KEY", S("WEAPON_UNARMED"))), A(1));
        native("TASK_START_SCENARIO_IN_PLACE", A(me), S("PROP_HUMAN_BUM_BIN"), A(0), A(1));
        g_stage = GRABBING;
        g_ms = 0;
        return;
    }

    g_ms += dt;                                 // GRABBING
    money("NGAMBIL DUIT... %d%%", g_ms >= 5000 ? 100 : g_ms / 50, 0.42f, 0.77f);
    if (g_ms < 5000) return;
    native("CLEAR_PED_TASKS", A(me));
    g_loot += 2000 + native("GET_GAME_TIMER") % 3000;
    wantedStars(player);
    if (++g_bags < 3) { g_stage = GRAB_WAIT; return; }
    releaseTeller();
    g_lastBank = g_bank;
    g_stage = ESCAPE;
    g_ms = 0;
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    memset(g_blip, 0, sizeof(g_blip));
    g_stage = IDLE;
    g_marked = false;
    g_labelMs = 10000;
    g_bank = g_lastBank = -1;
    g_teller = g_ms = g_loot = g_total = g_bags = g_last = 0;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    int dt = g_last ? now - g_last : 0;
    g_last = now;
    if (dt < 0 || dt > 250) dt = 0;
    rob(dt);
}

EXPORT void luvhub_plugin_unload() {
    reset();
    for (int i = 0; i < 6; i++)
        if (g_blip[i]) native("REMOVE_BLIP", S((const char*)&g_blip[i]));
    memset(g_blip, 0, sizeof(g_blip));
    g_call = nullptr;
}
