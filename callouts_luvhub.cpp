// Callouts untuk LuvHub - tahap 1: laporan warga, rute, tersangka kabur / melawan
// Ditulis ulang dari teks UnitedCallouts.so (bukan source asli). Alur & timing = perkiraan.
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define EXPORT extern "C" __attribute__((visibility("default")))
typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);
static CallNative g_call = nullptr;

static uint64_t A(int v)         { return (uint64_t)(int64_t)v; }
static uint64_t F(float v)       { uint32_t b; memcpy(&b, &v, 4); return b; }
static uint64_t S(const char* s) { return (uint64_t)(uintptr_t)s; }
static uint64_t P(void* p)       { return (uint64_t)(uintptr_t)p; }

template <typename... T>
static int native(const char* name, T... args) {
    const uint64_t in[] = { args..., 0 };
    uint64_t out[8] = {0};
    if (!g_call || !g_call(name, in, (int)sizeof...(args), out)) return 0;
    return (int)out[0];
}

struct Vec { float x, y, z; };

static Vec vecNative(const char* name, const uint64_t* in, int n) {
    uint64_t out[8] = {0};
    Vec v = {0, 0, 0};
    if (g_call && g_call(name, in, n, out)) {
        memcpy(&v.x, &out[0], 4); memcpy(&v.y, &out[1], 4); memcpy(&v.z, &out[2], 4);
    }
    return v;
}
static Vec posOf(int e) { const uint64_t in[] = { A(e), A(1) }; return vecNative("GET_ENTITY_COORDS", in, 2); }
static float dist2d(Vec a, Vec b) { return hypotf(a.x - b.x, a.y - b.y); }

static void text(const char* s, float x, float y) {
    native("SET_TEXT_FONT", A(0));
    native("SET_TEXT_SCALE", F(0.0f), F(0.4f));
    native("SET_TEXT_COLOUR", A(255), A(255), A(255), A(255));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

enum State { IDLE, OFFER, ENROUTE, SCENE, DONE };
static State g_state = IDLE;
static int g_timer = 15000, g_last = 0, g_ped = 0, g_blip = 0;
static bool g_hostile = false, g_surrender = false;
static Vec g_spot = {0, 0, 0};
static const char* g_msg = "";

static void clearScene() {
    if (g_blip) native("REMOVE_BLIP", P(&g_blip));
    if (g_ped) native("SET_PED_AS_NO_LONGER_NEEDED", P(&g_ped));
    g_blip = g_ped = 0;
}

static void finish(const char* msg) {
    clearScene();
    g_msg = msg;
    g_state = DONE;
    g_timer = 6000;
}

static bool spawnSuspect(int me) {
    float ground = 0.0f;
    if (!native("GET_GROUND_Z_FOR_3D_COORD", F(g_spot.x), F(g_spot.y), F(g_spot.z + 50.0f),
                P(&ground), A(0), A(0))) return false;
    int model = native("GET_HASH_KEY", S("a_m_y_downtown_01"));
    native("REQUEST_MODEL", A(model));
    if (!native("HAS_MODEL_LOADED", A(model))) return false;
    g_ped = native("CREATE_PED", A(4), A(model), F(g_spot.x), F(g_spot.y), F(ground + 1.0f), F(0.0f), A(0), A(0));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    if (!g_ped) return false;

    native("SET_ENTITY_AS_MISSION_ENTITY", A(g_ped), A(1), A(1));
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_ped), A(1));
    if (g_blip) native("REMOVE_BLIP", P(&g_blip));
    g_blip = native("ADD_BLIP_FOR_ENTITY", A(g_ped));

    g_hostile = (native("GET_GAME_TIMER") / 1000) % 2 == 0;
    if (g_hostile) {
        native("GIVE_WEAPON_TO_PED", A(g_ped), A(native("GET_HASH_KEY", S("WEAPON_KNIFE"))), A(1), A(0), A(1));
        native("TASK_COMBAT_PED", A(g_ped), A(me), A(0), A(16));
    } else {
        native("TASK_SMART_FLEE_PED", A(g_ped), A(me), F(200.0f), A(-1), A(0), A(0));
    }
    return true;
}

static void tickCallout(int dt) {
    int me = native("PLAYER_PED_ID");
    Vec my = posOf(me);
    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));        // 27 = tombol HP
    bool press = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27));
    if (g_timer > 0) g_timer -= dt;

    switch (g_state) {
    case IDLE:
        if (g_timer <= 0) { g_state = OFFER; g_timer = 20000; }
        break;

    case OFFER:
        text("Kepada unit terdekat, ada laporan dari masyarakat. Mohon konfirmasi.", 0.22f, 0.77f);
        text("TEKAN HP = TERIMA", 0.42f, 0.82f);
        if (press) {
            const uint64_t in[] = { A(me), F(0.0f), F(150.0f), F(0.0f) };
            g_spot = vecNative("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4);
            g_blip = native("ADD_BLIP_FOR_COORD", F(g_spot.x), F(g_spot.y), F(g_spot.z));
            native("SET_BLIP_ROUTE", A(g_blip), A(1));
            g_state = ENROUTE;
        } else if (g_timer <= 0) { g_state = IDLE; g_timer = 30000; }
        break;

    case ENROUTE:
        text("Delapan enam, unit kami meluncur ke lokasi.", 0.33f, 0.77f);
        text("Ikuti rute kuning di peta.", 0.40f, 0.82f);
        if (dist2d(my, g_spot) < 60.0f && spawnSuspect(me)) g_state = SCENE;
        break;

    case SCENE: {
        if (!native("DOES_ENTITY_EXIST", A(g_ped)) || native("IS_PED_DEAD_OR_DYING", A(g_ped), A(1))) {
            finish("Tersangka tidak bisa diamankan.");
            break;
        }
        float d = dist2d(my, posOf(g_ped));
        if (d > 300.0f) { finish("Tersangka lolos."); break; }

        // Bidik dari dekat = tersangka menyerah
        if (!g_surrender && d < 15.0f &&
            native("IS_PLAYER_FREE_AIMING_AT_ENTITY", A(native("PLAYER_ID")), A(g_ped))) {
            g_surrender = true;
            native("REMOVE_ALL_PED_WEAPONS", A(g_ped), A(1));
            native("CLEAR_PED_TASKS_IMMEDIATELY", A(g_ped));
            native("TASK_HANDS_UP", A(g_ped), A(-1), A(me), A(-1), A(0));
        }

        if (!g_surrender) {
            text(g_hostile ? "Mohon bantuan unit tambahan, segera merapat."
                           : "Yang bersangkutan melarikan diri, unit melakukan pengejaran!", 0.28f, 0.77f);
        } else if (d < 2.5f) {
            text("TEKAN HP = BORGOL", 0.41f, 0.77f);
            if (press) {
                native("CLEAR_PED_TASKS_IMMEDIATELY", A(g_ped));
                native("SET_ENABLE_HANDCUFFS", A(g_ped), A(1));
                finish("Tersangka diborgol. Situasi aman terkendali, unit kembali patroli.");
            }
        } else {
            text("DEKATI TERSANGKA", 0.42f, 0.77f);
        }
        break;
    }

    case DONE:
        text(g_msg, 0.24f, 0.77f);
        if (g_timer <= 0) { g_surrender = false; g_state = IDLE; g_timer = 30000; }
        break;
    }
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_state = IDLE;
    g_timer = 15000;
    g_last = g_ped = g_blip = 0;
    g_surrender = false;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    int dt = g_last ? now - g_last : 0;
    g_last = now;
    if (dt < 0 || dt > 250) dt = 0;
    tickCallout(dt);
}

EXPORT void luvhub_plugin_unload() {
    clearScene();
    g_call = nullptr;
}
