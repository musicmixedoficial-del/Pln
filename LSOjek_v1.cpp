// LSOjek V1 - mod ojek untuk LuvHub
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);
static CallNative g_call = nullptr;

static uint64_t A(int v)   { return (uint64_t)(int64_t)v; }
static uint64_t F(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
static uint64_t S(const void* p) { return (uint64_t)(uintptr_t)p; }

template <typename... T>
static uint64_t raw(const char* name, T... args) {
    const uint64_t in[] = { args..., 0 };
    uint64_t out[8] = {0};
    if (!g_call || !g_call(name, in, (int)sizeof...(args), out)) return 0;
    return out[0];
}
template <typename... T> static int native(const char* n, T... a) { return (int)raw(n, a...); }
template <typename... T> static bool yes(const char* n, T... a) { return raw(n, a...) & 0xFF; }

static void text(const char* s, float x, float y) {
    native("SET_TEXT_FONT", A(0));
    native("SET_TEXT_SCALE", F(0.0f), F(0.4f));
    native("SET_TEXT_COLOUR", A(255), A(255), A(255), A(255));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

struct Place { const char* name; float x, y, z; };
static const Place kPlace[7] = {
    {"LEGION SQUARE", 215.0f, -920.0f, 30.0f},
    {"RS PILLBOX", 295.0f, -590.0f, 43.0f},
    {"BANDARA", -1037.0f, -2737.0f, 20.0f},
    {"PANTAI VESPUCCI", -1200.0f, -1480.0f, 4.0f},
    {"VINEWOOD", 300.0f, 190.0f, 104.0f},
    {"DERMAGA DEL PERRO", -1630.0f, -1015.0f, 13.0f},
    {"MIRROR PARK", 1150.0f, -650.0f, 57.0f},
};

enum Stage { WAIT_ORDER, PICKUP, BOARDING, RIDE };
static Stage g_stage = WAIT_ORDER;
static int g_ped = 0, g_blip = 0, g_dest = 0, g_fare = 0, g_total = 0, g_ms = 0, g_last = 0;

static bool g_on = false;
static int g_hold = 0, g_info = 0;

static bool position(int ent, float fwd, float* p) {
    const uint64_t in[] = { A(ent), F(0.0f), F(fwd), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&p[i], &out[i], 4);
    return true;
}

static void removeBlip() {
    if (g_blip) native("REMOVE_BLIP", S(&g_blip));
    g_blip = 0;
}

static void reset() {
    removeBlip();
    if (g_ped && yes("DOES_ENTITY_EXIST", A(g_ped))) native("SET_PED_AS_NO_LONGER_NEEDED", S(&g_ped));
    g_ped = 0;
    g_ms = 0;
    g_stage = WAIT_ORDER;
}

static void spawnPassenger(int me) {
    float p[3];
    if (!position(me, 80.0f, p)) return;
    uint64_t safe[3] = {0};   // Vector3
    if (!yes("GET_SAFE_COORD_FOR_PED", F(p[0]), F(p[1]), F(p[2]), A(1), S(safe), A(16))) return;
    float x, y, z;
    memcpy(&x, &safe[0], 4);
    memcpy(&y, &safe[1], 4);
    memcpy(&z, &safe[2], 4);
    int model = native("GET_HASH_KEY", S("a_m_y_hipster_01"));
    native("REQUEST_MODEL", A(model));
    if (!yes("HAS_MODEL_LOADED", A(model))) return;
    g_ped = native("CREATE_PED", A(4), A(model), F(x), F(y), F(z), F(0.0f), A(0), A(1));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    if (!g_ped) return;
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_ped), A(1));
    g_blip = native("ADD_BLIP_FOR_ENTITY", A(g_ped));
    native("SET_BLIP_COLOUR", A(g_blip), A(5));
    native("SET_BLIP_ROUTE", A(g_blip), A(1));
    g_stage = PICKUP;
}

static bool stopped(int veh) {
    uint32_t bits = (uint32_t)raw("GET_ENTITY_SPEED", A(veh));
    float speed;
    memcpy(&speed, &bits, 4);
    return speed < 1.0f;
}

static void ojek(int dt) {
    int me = native("PLAYER_PED_ID");
    if (yes("IS_PED_DEAD_OR_DYING", A(me), A(1))) { reset(); return; }
    char buf[96];
    bool onBike = yes("IS_PED_ON_ANY_BIKE", A(me));

    // di atas motor: tahan tombol HP 6 detik untuk nyala/mati
    if (onBike) {
        native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
        if (yes("IS_DISABLED_CONTROL_PRESSED", A(0), A(27))) {
            if (g_hold >= 0) g_hold += dt;
        } else {
            g_hold = 0;
        }
        if (g_hold >= 6000) {
            g_on = !g_on;
            if (!g_on) reset();
            g_hold = -1;      // harus dilepas dulu sebelum bisa ganti lagi
            g_info = 4000;
        } else if (g_hold > 0) {
            snprintf(buf, sizeof(buf), "TAHAN HP... %d", 6 - g_hold / 1000);
            text(buf, 0.45f, 0.65f);
        }
    } else {
        g_hold = 0;
    }
    if (g_info > 0) {
        g_info -= dt;
        text(g_on ? "MODE OJEK: ON" : "MODE OJEK: OFF", 0.43f, 0.65f);
    }
    if (!g_on) return;

    if (g_total > 0) {
        snprintf(buf, sizeof(buf), "PENDAPATAN OJEK: $%d", g_total);
        text(buf, 0.40f, 0.17f);
    }
    int veh = onBike ? native("GET_VEHICLE_PED_IS_IN", A(me), A(0)) : 0;

    if (g_stage == WAIT_ORDER) {
        if (!onBike) { g_ms = 0; return; }
        g_ms += dt;
        text("OJEK ONLINE: MENCARI ORDERAN...", 0.36f, 0.71f);
        if (g_ms >= 8000) spawnPassenger(me);
        return;
    }

    if (!yes("DOES_ENTITY_EXIST", A(g_ped)) || yes("IS_PED_DEAD_OR_DYING", A(g_ped), A(1))) { reset(); return; }

    if (g_stage == PICKUP) {
        text("JEMPUT PENUMPANG, BERHENTI DI DEKATNYA", 0.33f, 0.71f);
        if (!onBike || !yes("IS_ENTITY_AT_ENTITY", A(me), A(g_ped), F(6.0f), F(6.0f), F(3.0f), A(0), A(1), A(0))
            || !stopped(veh)) return;
        removeBlip();
        g_stage = BOARDING;
        g_ms = 5000;
        return;
    }

    if (g_stage == BOARDING) {
        text("TUNGGU PENUMPANG NAIK", 0.40f, 0.71f);
        if (!onBike) return;
        if (!yes("IS_PED_IN_VEHICLE", A(g_ped), A(veh), A(0))) {
            g_ms += dt;
            if (g_ms >= 5000) {
                native("TASK_ENTER_VEHICLE", A(g_ped), A(veh), A(10000), A(0), F(1.0f), A(1), A(0));
                g_ms = 0;
            }
            return;
        }
        float p[3];
        if (!position(me, 0.0f, p)) return;
        g_dest = native("GET_GAME_TIMER") % 7;
        float best = 0;
        for (int i = 0; i < 7; i++) {   // lewati tujuan yang terlalu dekat
            const Place& t = kPlace[g_dest];
            best = (t.x - p[0]) * (t.x - p[0]) + (t.y - p[1]) * (t.y - p[1]);
            if (best > 300.0f * 300.0f) break;
            g_dest = (g_dest + 1) % 7;
        }
        g_fare = 20 + (int)(__builtin_sqrtf(best) / 20.0f);
        const Place& t = kPlace[g_dest];
        g_blip = native("ADD_BLIP_FOR_COORD", F(t.x), F(t.y), F(t.z));
        native("SET_BLIP_COLOUR", A(g_blip), A(5));
        native("SET_BLIP_ROUTE", A(g_blip), A(1));
        g_stage = RIDE;
        return;
    }

    const Place& t = kPlace[g_dest];   // RIDE
    if (!yes("IS_PED_IN_ANY_VEHICLE", A(g_ped), A(0))) { text("PENUMPANG TURUN, ORDERAN BATAL", 0.36f, 0.71f); reset(); return; }
    snprintf(buf, sizeof(buf), "ANTAR KE %s - $%d", t.name, g_fare);
    text(buf, 0.36f, 0.71f);
    if (!onBike || !stopped(veh)
        || !yes("IS_ENTITY_AT_COORD", A(me), F(t.x), F(t.y), F(t.z), F(15.0f), F(15.0f), F(15.0f), A(0), A(1), A(0))) return;
    native("TASK_LEAVE_VEHICLE", A(g_ped), A(veh), A(0));
    native("PLAY_SOUND_FRONTEND", A(-1), S("PICK_UP"), S("HUD_FRONTEND_DEFAULT_SOUNDSET"), A(1));
    g_total += g_fare;
    reset();
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_stage = WAIT_ORDER;
    g_ped = g_blip = g_total = g_ms = g_last = 0;
    g_on = false;
    g_hold = g_info = 0;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    int dt = g_last ? now - g_last : 0;
    g_last = now;
    if (dt < 0 || dt > 250) dt = 0;
    ojek(dt);
}

EXPORT void luvhub_plugin_unload() {
    reset();
    g_call = nullptr;
}
