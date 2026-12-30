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
static int g_api[4] = {0, 0, 0, 0};
static bool g_pose = false, g_mendarat = false;
static bool g_suit = false;  // lagi pake armor (g_on = lagi terbang)

// NOS di dua kaki, looped = gak berhenti sampe armor dimatiin
static void nos(int me) {
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    const int tulang[4] = { 14201, 52301, 18905, 57005 };  // kaki kiri, kanan, tangan kiri, kanan
    for (int i = 0; i < 4; i++) {
        if (g_api[i] && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_api[i])) & 0xff)) {
            native("SET_PARTICLE_FX_LOOPED_EVOLUTION", A(g_api[i]), S("throttle"), F(1.0f), A(0));
            continue;
        }
        native("USE_PARTICLE_FX_ASSET", S("core"));
        g_api[i] = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S("veh_exhaust_afterburner"), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(90.0f), F(0.0f),
                          A(native("GET_PED_BONE_INDEX", A(me), A(tulang[i]))), F(i < 2 ? 0.15f : 0.06f), A(0), A(0), A(0));  // ukuran NOS (kaki : tangan)
    }
}

// Badan tegak, tangan di samping. Miringnya diatur pas terbang
static void pose(int me, bool ngebut) {
    const char* dict = ngebut ? "swimming@scuba" : "amb@world_human_stand_impatient@male@no_sign@base";
    const char* klip = ngebut ? "dive_glide" : "base";
    native("REQUEST_ANIM_DICT", S(dict));
    if (!(native("HAS_ANIM_DICT_LOADED", S(dict)) & 0xff)) return;
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(dict), S(klip), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(dict), S(klip), F(8.0f), F(-8.0f), A(-1), A(1), F(0.0f), A(0), A(0), A(0));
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
    if (g_suit && sekarang != mk47) {
        g_modelAsli = sekarang;
        gantiModel(mk47);
    } else if (!g_suit && g_modelAsli && sekarang == mk47) {
        if (gantiModel(g_modelAsli)) g_modelAsli = 0;
    }
}

// Animasi bawaan game: berubah (pamer otot) dan jongkok ala superhero
static const char* BERUBAH = "anim@mp_player_intupperkarate_chops";  // dari MK47.ini
static const char* JONGKOK = "amb@medic@standing@kneel@base";
static int g_berubah = 0, g_lepas = 0;  // waktu selesai animasi

static void mainkan(int me, const char* dict, const char* nama, int lama) {
    if (native("HAS_ANIM_DICT_LOADED", S(dict)) & 0xff)
        native("TASK_PLAY_ANIM", A(me), S(dict), S(nama), F(8.0f), F(-4.0f), A(lama), A(0), F(0.0f), A(0), A(0), A(0));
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
    g_mendarat = false;
    for (int& h : g_api) { if (h) native("STOP_PARTICLE_FX_LOOPED", A(h), A(0)); h = 0; }
    if (g_pose) native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
    g_pose = false;
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(1));
    native("GIVE_WEAPON_TO_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))), A(1), A(0), A(0));
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_on = g_suit = false;
    g_berubah = g_lepas = 0;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    int now = native("GET_GAME_TIMER");

    // Lompat (22) 2x cepat = armor ON / OFF
    // HP (27) ketuk 1x = pake / lepas armor
    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27)) & 0xff) {
        if (!g_berubah) {
            if (g_on) matikan(me);
            mainkan(me, BERUBAH, "enter_fp", 1200);
            g_berubah = now + 1200;
        }
    }
    native("REQUEST_ANIM_DICT", S(BERUBAH));
    native("REQUEST_ANIM_DICT", S(JONGKOK));
    // Abis animasi baru ganti skin
    if (g_berubah && now >= g_berubah) {
        g_berubah = 0;
        g_suit = !g_suit;
        if (!g_suit) native("SET_ENTITY_INVINCIBLE", A(me), A(0));
    }
    if (g_suit && (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(22)) & 0xff)) {
        if (g_ketuk && now - g_ketuk < 600) {
            g_ketuk = 0;
            if (g_on) g_mendarat = true;  // turun dulu, baru mati
            else if (!g_lepas) { mainkan(me, JONGKOK, "base", 600); g_lepas = now + 600; }  // ancang-ancang
        } else g_ketuk = now;
    }
    if (g_lepas && now >= g_lepas) {
        g_lepas = 0;
        g_on = true;
        g_mendarat = false;
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(15.0f));
    }
    skin();
    me = native("PLAYER_PED_ID");  // id ped berubah abis ganti model
    if (g_suit) {
        native("SET_ENTITY_INVINCIBLE", A(me), A(1));
        native("SET_EXPLOSIVE_AMMO_THIS_FRAME", A(pl));
        native("SET_EXPLOSIVE_MELEE_THIS_FRAME", A(pl));
    }
    if (!g_on || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) return;

    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    for (int c : {21, 22}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));

    nos(me);
    pose(me, -analog(31) > 0.4f);

    // Mendarat: abis lompat 2x, atau tahan lari pas udah deket tanah
    const uint64_t siapa[] = { A(me) };
    uint64_t hasil[8] = {0};
    float tinggi = 100.0f;
    if (g_call("GET_ENTITY_HEIGHT_ABOVE_GROUND", siapa, 1, hasil)) memcpy(&tinggi, &hasil[0], 4);
    if (tinggi < 2.0f && (g_mendarat || analog(21) > 0.5f)) {
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
        matikan(me);
        mainkan(me, JONGKOK, "base", 1200);  // mendarat ala superhero
        return;
    }
    if (g_mendarat) {
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(tinggi > 15.0f ? -20.0f : -6.0f));
        return;
    }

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
    native("SET_ENTITY_VELOCITY", A(me), F(-sinf(yaw) * cosf(pitch) * maju), F(cosf(yaw) * cosf(pitch) * maju), F(sinf(pitch) * maju + naik));

    // Diem = tegak. Ngebut = badan rebah, kepala di depan (ikut naik/nukik kamera)
    static float miring = 0;
    float laju = maju / 35.0f;
    // dive_glide udah posisi rebah, jadi cukup ikut miring kamera
    float target = laju > 0.4f ? pitch / 0.0174533f : 0.0f;
    miring += (target - miring) * 0.12f;  // pelan-pelan biar halus
    native("SET_ENTITY_ROTATION", A(me), F(miring), F(0.0f), F(yaw / 0.0174533f), A(2), A(1));
}

EXPORT void luvhub_plugin_unload() {
    if (g_call) {
        int me = native("PLAYER_PED_ID");
        if (g_on) matikan(me);
        if (g_suit) native("SET_ENTITY_INVINCIBLE", A(me), A(0));
    }
    g_call = nullptr;
}
