// Armor terbang: terbang, kebal, pukulan & peluru meledak. Plugin berdiri sendiri
#include <stdint.h>
#include <string.h>
#include <dlfcn.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);
static CallNative g_call = nullptr;

static uint64_t A(int v)   { return (uint64_t)(int64_t)v; }
static uint64_t F(float v) { uint32_t b; __builtin_memcpy(&b, &v, 4); return b; }
static uint64_t S(const char* s) { return (uint64_t)(uintptr_t)s; }

template <typename... T>
static int native(const char* name, T... args) {
    const uint64_t in[] = { args..., 0 };
    uint64_t out[8] = {0};
    if (!g_call || !g_call(name, in, (int)sizeof...(args), out)) return 0;
    return (int)out[0];
}

#include <math.h>
#include <initializer_list>

static bool g_on = false;
static int g_ketuk = 0;
static int g_api[2] = {0, 0};
static bool g_pose = false;

// NOS di dua kaki, looped = gak berhenti sampe armor dimatiin
static void nos(int me) {
    native("REQUEST_NAMED_PTFX_ASSET", S("veh_xs_vehicle_mods"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("veh_xs_vehicle_mods")) & 0xff)) return;
    const int tulang[2] = { 14201, 52301 };  // kaki kiri, kanan
    for (int i = 0; i < 2; i++) {
        if (g_api[i] && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_api[i])) & 0xff)) continue;
        native("USE_PARTICLE_FX_ASSET", S("veh_xs_vehicle_mods"));
        g_api[i] = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S("veh_nitrous"), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(90.0f), F(0.0f),
                          A(native("GET_PED_BONE_INDEX", A(me), A(tulang[i]))), F(0.35f), A(0), A(0), A(0));  // ukuran NOS
    }
}

static void pose(int me) {
    native("REQUEST_ANIM_DICT", S("skydive@base"));
    if (!(native("HAS_ANIM_DICT_LOADED", S("skydive@base")) & 0xff)) return;
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S("skydive@base"), S("free_idle"), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S("skydive@base"), S("free_idle"), F(8.0f), F(-8.0f), A(-1), A(1), F(0.0f), A(0), A(0), A(0));
    g_pose = true;
}

static int g_modelAsli = 0;

// Ganti model karakter. false = belum ke-load / model gak ada
static bool gantiModel(int hash) {
    if (!(native("IS_MODEL_IN_CDIMAGE", A(hash)) & 0xff)) return false;
    native("REQUEST_MODEL", A(hash));
    if (!(native("HAS_MODEL_LOADED", A(hash)) & 0xff)) return false;
    native("SET_PLAYER_MODEL", A(native("PLAYER_ID")), A(hash));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(hash));
    return true;
}

// ON = pake skin MK47, OFF = balik ke karakter asli
static void skin() {
    int me = native("PLAYER_PED_ID");
    int sekarang = native("GET_ENTITY_MODEL", A(me));
    int mk47 = native("GET_HASH_KEY", S("MK47"));
    if (g_on && sekarang != mk47) {
        g_modelAsli = sekarang;
        gantiModel(mk47);
    } else if (!g_on && g_modelAsli && sekarang == mk47) {
        if (gantiModel(g_modelAsli)) g_modelAsli = 0;
    }
}

static float analog(int c) {
    const uint64_t in[] = { A(0), A(c) };
    uint64_t out[8] = {0};
    if (!g_call("GET_DISABLED_CONTROL_NORMAL", in, 2, out)) return 0;
    float v;
    memcpy(&v, &out[0], 4);
    return v;
}

static void matikan(int me) {
    g_on = false;
    for (int& h : g_api) { if (h) native("STOP_PARTICLE_FX_LOOPED", A(h), A(0)); h = 0; }
    if (g_pose) native("CLEAR_PED_TASKS", A(me));
    g_pose = false;
    native("SET_ENTITY_INVINCIBLE", A(me), A(0));
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(1));
    native("GIVE_WEAPON_TO_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))), A(1), A(0), A(0));
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_on = false;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    int now = native("GET_GAME_TIMER");

    // Lompat (22) 2x cepat = armor ON / OFF
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(22)) & 0xff) {
        if (g_ketuk && now - g_ketuk < 350) {
            g_ketuk = 0;
            if (g_on) matikan(me);
            else g_on = true;
        } else g_ketuk = now;
    }
    skin();
    me = native("PLAYER_PED_ID");  // id ped berubah abis ganti model
    if (!g_on || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) return;

    native("SET_ENTITY_INVINCIBLE", A(me), A(1));
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    native("SET_EXPLOSIVE_AMMO_THIS_FRAME", A(pl));
    native("SET_EXPLOSIVE_MELEE_THIS_FRAME", A(pl));
    for (int c : {21, 22}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));

    nos(me);
    pose(me);

    // Arah terbang ngikutin kamera
    const uint64_t in[] = { A(2) };
    uint64_t out[8] = {0};
    if (!g_call("GET_GAMEPLAY_CAM_ROT", in, 1, out)) return;
    float pitch, yaw;
    memcpy(&pitch, &out[0], 4);
    memcpy(&yaw, &out[2], 4);
    pitch *= 0.0174533f;
    yaw *= 0.0174533f;

    float maju = -analog(31) * 35.0f;
    float naik = (analog(22) - analog(21)) * 15.0f;  // tahan lompat = naik, lari = turun
    native("SET_ENTITY_HEADING", A(me), F(yaw / 0.0174533f));
    native("SET_ENTITY_VELOCITY", A(me), F(-sinf(yaw) * cosf(pitch) * maju), F(cosf(yaw) * cosf(pitch) * maju), F(sinf(pitch) * maju + naik));
}

EXPORT void luvhub_plugin_unload() {
    if (g_call && g_on) matikan(native("PLAYER_PED_ID"));
    g_call = nullptr;
}
