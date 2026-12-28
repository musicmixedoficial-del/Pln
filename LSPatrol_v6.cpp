// LSPatrol V6 - call convention taken from the working Gore.so
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);

static CallNative g_call = nullptr;
static bool g_police = false, g_sprintFired = false;
static int g_last = 0, g_sprintMs = 0, g_jumpMs = 0, g_flashMs = 0;

// --- Suara "lo awas!" diputar lewat AAudio (Android 8+) ---
#include "lo_awas.h"
#include "tilang_sound.h"
static void* g_audio = nullptr;      // libaaudio.so
static void* g_stream = nullptr;
static int g_pos = 0;
static const int16_t* g_snd = nullptr;   // suara yang sedang diputar
static int g_sndLen = 0;
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int onAudio(void*, void*, void* out, int32_t frames) {
    int16_t* o = (int16_t*)out;
    for (int i = 0; i < frames; i++) o[i] = g_pos < g_sndLen ? g_snd[g_pos++] : 0;
    return g_pos < g_sndLen ? 0 : 1;   // 0 = lanjut, 1 = berhenti
}

template <typename T> static T sym(const char* n) { return (T)dlsym(g_audio, n); }

static void stopSound() {
    if (g_stream) sym<int (*)(void*)>("AAudioStream_close")(g_stream);
    g_stream = nullptr;
}

static void playSound(const int16_t* data, int len) {
    if (!g_audio) g_audio = dlopen("libaaudio.so", RTLD_NOW);
    if (!g_audio) return;
    stopSound();
    void* b = nullptr;
    if (sym<int (*)(void**)>("AAudio_createStreamBuilder")(&b) != 0) return;
    typedef void (*Set)(void*, int32_t);
    sym<Set>("AAudioStreamBuilder_setFormat")(b, 1);        // PCM 16-bit
    sym<Set>("AAudioStreamBuilder_setChannelCount")(b, 1);
    sym<Set>("AAudioStreamBuilder_setSampleRate")(b, 22050);
    typedef int (*Cb)(void*, void*, void*, int32_t);
    sym<void (*)(void*, Cb, void*)>("AAudioStreamBuilder_setDataCallback")(b, onAudio, nullptr);
    g_snd = data;
    g_sndLen = len;
    g_pos = 0;
    if (sym<int (*)(void*, void**)>("AAudioStreamBuilder_openStream")(b, &g_stream) == 0)
        sym<int (*)(void*)>("AAudioStream_requestStart")(g_stream);
    else g_stream = nullptr;
    sym<int (*)(void*)>("AAudioStreamBuilder_delete")(b);
}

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

// Todong pistol ke siapa saja, lalu tekan tombol HP untuk memborgol.
static int g_count = 0, g_target = 0, g_done[32];
static int g_holdMs = 0;              // sisa waktu target masih diingat
static int g_arrest = 0, g_arrestMs = 0;   // tersangka yang sedang diborgol

static void play(int ped, const char* dict, const char* anim, int ms, int flag) {
    native("TASK_PLAY_ANIM", A(ped), S(dict), S(anim), F(8.0f), F(-8.0f),
           A(ms), A(flag), F(0.0f), A(0), A(0), A(0));
}

static void finishArrest(bool success) {
    if (!g_arrest) return;
    native("DETACH_ENTITY", A(g_arrest), A(1), A(0));
    native("CLEAR_PED_TASKS", A(native("PLAYER_PED_ID")));
    if (success) {
        native("SET_ENABLE_HANDCUFFS", A(g_arrest), A(1));
        play(g_arrest, "mp_arresting", "idle", -1, 49);
        g_done[g_count++ % 32] = g_arrest;
    }
    g_arrest = g_arrestMs = 0;
}

static void resetMission() { finishArrest(false); g_count = g_holdMs = g_target = 0; memset(g_done, 0, sizeof(g_done)); }

static void mission(int dt) {
    char info[] = "TERTANGKAP: 000";
    int n = g_count > 999 ? 999 : g_count, L = sizeof(info) - 1;
    info[L - 3] = (char)('0' + n / 100);
    info[L - 2] = (char)('0' + n / 10 % 10);
    info[L - 1] = (char)('0' + n % 10);
    text(info, 0.42f, 0.12f);
    if (g_count >= 3) text("MISI 3 TERSANGKA SELESAI!", 0.38f, 0.16f);

    native("REQUEST_ANIM_DICT", S("mp_arresting"));
    native("REQUEST_ANIM_DICT", S("mp_arrest_paired"));
    if (g_arrest) {
        native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
        g_arrestMs += dt;
        text("NPC: \"LO AWAS!\"", 0.40f, 0.82f);
        if (g_arrestMs >= 3800) finishArrest(true);
        return;
    }

    int me = native("PLAYER_PED_ID");
    bool armed = native("IS_PED_ARMED", A(me), A(4));   // 4 = senjata api
    int ped = 0;
    if (armed && native("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", A(native("PLAYER_ID")), S((const char*)&ped))
        && ped && ped != me
        && native("IS_ENTITY_A_PED", A(ped))
        && !native("IS_PED_DEAD_OR_DYING", A(ped), A(1))
        && !native("IS_PED_IN_ANY_VEHICLE", A(ped), A(0))) {
        bool done = false;
        for (int i = 0; i < (g_count < 32 ? g_count : 32); i++) done = done || g_done[i] == ped;
        if (!done) {
            if (ped != g_target) {
                native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(ped), A(1));
                native("TASK_HANDS_UP", A(ped), A(6000), A(me), A(-1), A(0));
            }
            g_target = ped;
            g_holdMs = 3000;
        }
    }
    if (g_holdMs > 0) g_holdMs -= dt;
    if (!armed || g_holdMs <= 0 || !native("DOES_ENTITY_EXIST", A(g_target))) g_target = 0;
    ped = g_target;
    if (!ped) return;

    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));   // 27 = tombol HP
    if (!native("IS_ENTITY_AT_ENTITY", A(ped), A(me), F(3.0f), F(3.0f), F(3.0f), A(0), A(1), A(0))) {
        text("DEKATI TARGET", 0.43f, 0.77f);
        return;
    }
    text("TEKAN HP = BORGOL", 0.41f, 0.77f);
    if (!native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27))
        || !native("HAS_ANIM_DICT_LOADED", S("mp_arresting"))
        || !native("HAS_ANIM_DICT_LOADED", S("mp_arrest_paired"))) return;

    native("CLEAR_PED_TASKS_IMMEDIATELY", A(ped));
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(ped), A(1));
    native("ATTACH_ENTITY_TO_ENTITY", A(ped), A(me), A(11816), F(-0.1f), F(0.45f), F(0.0f),
           F(0.0f), F(0.0f), F(20.0f), A(0), A(0), A(0), A(0), A(2), A(1));
    play(me, "mp_arrest_paired", "cop_p2_back_right", 3800, 0);
    play(ped, "mp_arrest_paired", "crook_p2_back_right", 3800, 0);
    g_arrest = ped;
    g_arrestMs = 0;
    playSound(kLoAwas, COUNT(kLoAwas));
    g_target = g_holdMs = 0;
}

// --- Ganti karakter jadi polisi saat Police Mode ON ---
static int g_origModel = 0;          // 0 = karakter belum diganti

static bool setModel(int model) {
    native("REQUEST_MODEL", A(model));
    if (!native("HAS_MODEL_LOADED", A(model))) return false;   // coba lagi frame berikutnya
    native("SET_PLAYER_MODEL", A(native("PLAYER_ID")), A(model));
    int me = native("PLAYER_PED_ID");
    native("SET_PED_DEFAULT_COMPONENT_VARIATION", A(me));
    native("GIVE_WEAPON_TO_PED", A(me), A(native("GET_HASH_KEY", S("WEAPON_PISTOL"))), A(100), A(0), A(1));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    return true;
}

static void uniform() {
    if (g_police && !g_origModel) {
        int old = native("GET_ENTITY_MODEL", A(native("PLAYER_PED_ID")));
        if (setModel(native("GET_HASH_KEY", S("s_m_y_cop_01")))) g_origModel = old;
    } else if (!g_police && g_origModel) {
        if (setModel(g_origModel)) g_origModel = 0;
    }
}

// --- Bidik 3 kali dalam 4 detik = panggil mobil polisi ---
static int g_aimCount = 0, g_aimWindow = 0, g_cooldown = 0;
static bool g_wasAiming = false, g_wantCar = false;

// Hasil vector: x, y, z masing-masing di slot 8 byte
static bool coords(float side, float front, float v[3]) {
    const uint64_t in[] = { A(native("PLAYER_PED_ID")), F(side), F(front), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&v[i], &out[i], 4);
    return true;
}

static bool spawnCar() {
    int car = native("GET_HASH_KEY", S("police"));
    native("REQUEST_MODEL", A(car));
    if (!native("HAS_MODEL_LOADED", A(car))) return false;

    float at[3];
    if (!coords(3.0f, 3.0f, at)) return true;
    float heading = 0.0f;
    int h = native("GET_ENTITY_HEADING", A(native("PLAYER_PED_ID")));
    memcpy(&heading, &h, 4);

    int veh = native("CREATE_VEHICLE", A(car), F(at[0]), F(at[1]), F(at[2]), F(heading), A(0), A(0));
    if (veh) native("SET_VEHICLE_ON_GROUND_PROPERLY", A(veh));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(car));
    return true;
}

static void backup(int dt) {
    bool aiming = native("IS_PED_ARMED", A(native("PLAYER_PED_ID")), A(4))
               && native("IS_PLAYER_FREE_AIMING", A(native("PLAYER_ID")));
    if (g_cooldown > 0) g_cooldown -= dt;
    if (g_aimWindow > 0) g_aimWindow -= dt; else g_aimCount = 0;

    if (aiming && !g_wasAiming && g_cooldown <= 0) {
        if (g_aimCount == 0) g_aimWindow = 4000;
        if (++g_aimCount >= 3) { g_wantCar = true; g_aimCount = 0; g_cooldown = 30000; }
    }
    g_wasAiming = aiming;

    if (g_wantCar && spawnCar()) g_wantCar = false;
    if (g_cooldown > 26000) text("MOBIL POLISI SIAP, SILAKAN NAIK", 0.40f, 0.20f);
}

// --- Kejahatan acak: jambret dan perampok toko ---
static int g_crim = 0, g_blip = 0, g_crimeTimer = 15000, g_crimeType = 1;
static bool g_robbery = false;       // menunggu pemain sampai di toko
static const float SHOP_X = 25.7f, SHOP_Y = -1346.0f, SHOP_Z = 29.5f;

static void endCrime() {
    if (g_blip) native("REMOVE_BLIP", S((const char*)&g_blip));
    if (g_crim) native("SET_PED_AS_NO_LONGER_NEEDED", S((const char*)&g_crim));
    g_crim = g_blip = 0;
    g_robbery = false;
    g_crimeTimer = 45000;
}

static int spawnCriminal(const char* model, float x, float y, float z) {
    int hash = native("GET_HASH_KEY", S(model));
    native("REQUEST_MODEL", A(hash));
    if (!native("HAS_MODEL_LOADED", A(hash))) return 0;
    int ped = native("CREATE_PED", A(4), A(hash), F(x), F(y), F(z), F(0.0f), A(0), A(0));
    if (ped) {
        native("SET_ENTITY_AS_MISSION_ENTITY", A(ped), A(1), A(1));
        g_blip = native("ADD_BLIP_FOR_ENTITY", A(ped));
    }
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(hash));
    return ped;
}

static void crime(int dt) {
    int me = native("PLAYER_PED_ID");

    if (g_crim) {
        for (int i = 0; i < (g_count < 32 ? g_count : 32); i++)
            if (g_done[i] == g_crim) { endCrime(); return; }
        if (!native("DOES_ENTITY_EXIST", A(g_crim)) || native("IS_PED_DEAD_OR_DYING", A(g_crim), A(1))
            || !native("IS_ENTITY_AT_ENTITY", A(g_crim), A(me), F(200.0f), F(200.0f), F(50.0f), A(0), A(1), A(0))) {
            endCrime();
            return;
        }
        text(g_crimeType ? "KEJAR PERAMPOK TOKO!" : "KEJAR JAMBRET!", 0.40f, 0.24f);
        return;
    }

    if (g_robbery) {
        text("ADA PERAMPOKAN TOKO! Cek waypoint di peta", 0.33f, 0.24f);
        if (native("IS_ENTITY_AT_COORD", A(me), F(SHOP_X), F(SHOP_Y), F(SHOP_Z),
                   F(40.0f), F(40.0f), F(20.0f), A(0), A(1), A(0))) {
            float at[3];
            if (!coords(0.0f, 12.0f, at)) return;
            g_crim = spawnCriminal("g_m_y_mexgoon_01", at[0], at[1], at[2]);
            if (g_crim) {
                native("GIVE_WEAPON_TO_PED", A(g_crim), A(native("GET_HASH_KEY", S("WEAPON_KNIFE"))), A(1), A(0), A(1));
                native("TASK_SMART_FLEE_PED", A(g_crim), A(me), F(150.0f), A(-1), A(0), A(0));
                g_robbery = false;
            }
        }
        return;
    }

    if (g_crimeTimer > 0) { g_crimeTimer -= dt; return; }

    if (g_crimeType == 0) {          // giliran berikutnya: perampokan
        g_crimeType = 1;
        g_robbery = true;
        native("SET_NEW_WAYPOINT", F(SHOP_X), F(SHOP_Y));
    } else {                         // jambret muncul di depan pemain
        float at[3];
        if (!coords(0.0f, 15.0f, at)) return;
        g_crim = spawnCriminal("a_m_y_downtown_01", at[0], at[1], at[2]);
        if (g_crim) {
            g_crimeType = 0;
            native("TASK_SMART_FLEE_PED", A(g_crim), A(me), F(150.0f), A(-1), A(0), A(0));
        }
    }
}

// --- Tekan tombol ganti karakter 3 kali = panggil 4 teman polisi ---
static int g_friend[4], g_presses = 0, g_pressWindow = 0;
static bool g_wantFriends = false;

static void dismissFriends() {
    for (int i = 0; i < 4; i++) {
        if (!g_friend[i]) continue;
        native("REMOVE_PED_FROM_GROUP", A(g_friend[i]));
        native("SET_PED_AS_NO_LONGER_NEEDED", S((const char*)&g_friend[i]));
        g_friend[i] = 0;
    }
}

static bool spawnFriends() {
    int cop = native("GET_HASH_KEY", S("s_m_y_cop_01"));
    native("REQUEST_MODEL", A(cop));
    if (!native("HAS_MODEL_LOADED", A(cop))) return false;

    dismissFriends();
    int group = native("GET_PLAYER_GROUP", A(native("PLAYER_ID")));
    int gun = native("GET_HASH_KEY", S("WEAPON_PISTOL"));
    for (int i = 0; i < 4; i++) {
        float at[3];
        if (!coords(-3.0f + 2.0f * i, -2.5f, at)) break;
        int ped = native("CREATE_PED", A(6), A(cop), F(at[0]), F(at[1]), F(at[2]), F(0.0f), A(0), A(0));
        if (!ped) continue;
        native("SET_ENTITY_AS_MISSION_ENTITY", A(ped), A(1), A(1));
        native("SET_PED_AS_GROUP_MEMBER", A(ped), A(group));
        native("GIVE_WEAPON_TO_PED", A(ped), A(gun), A(200), A(0), A(0));
        g_friend[i] = ped;
    }
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(cop));
    return true;
}

static void friends(int dt) {
    native("DISABLE_CONTROL_ACTION", A(0), A(19), A(1));   // 19 = ganti karakter
    if (g_pressWindow > 0) g_pressWindow -= dt; else g_presses = 0;

    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(19))) {
        if (g_presses == 0) g_pressWindow = 3000;
        if (++g_presses >= 3) { g_wantFriends = true; g_presses = 0; }
    }
    if (g_wantFriends && spawnFriends()) g_wantFriends = false;
}

// --- Anti wanted selama Police Mode ON ---
static bool g_noWanted = false;

static void wanted() {
    if (g_police) {
        int player = native("PLAYER_ID");
        native("SET_MAX_WANTED_LEVEL", A(0));
        native("CLEAR_PLAYER_WANTED_LEVEL", A(player));
        native("SET_POLICE_IGNORE_PLAYER", A(player), A(1));
        g_noWanted = true;
    } else if (g_noWanted) {
        native("SET_MAX_WANTED_LEVEL", A(5));
        native("SET_POLICE_IGNORE_PLAYER", A(native("PLAYER_ID")), A(0));
        g_noWanted = false;
    }
}

// --- Tilang: jalan kaki, dekati mobil lalu tekan tombol stealth ---
static int g_tCar = 0, g_tDriver = 0, g_tMs = 0, g_tLast = 0, g_tCount = 0, g_tReason = 0;
static int g_tWrite = 0;               // lama menulis surat tilang
static bool g_tWriting = false;

static void releaseTicket() {
    if (g_tWriting) native("CLEAR_PED_TASKS", A(native("PLAYER_PED_ID")));
    g_tWriting = false;
    g_tWrite = 0;
    if (g_tCar && native("DOES_ENTITY_EXIST", A(g_tCar))) {
        native("FREEZE_ENTITY_POSITION", A(g_tCar), A(0));
        if (g_tDriver && native("DOES_ENTITY_EXIST", A(g_tDriver))) {
            native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_tDriver), A(0));
            native("TASK_VEHICLE_DRIVE_WANDER", A(g_tDriver), A(g_tCar), F(18.0f), A(786603));
            native("SET_PED_AS_NO_LONGER_NEEDED", S((const char*)&g_tDriver));
        }
        native("SET_VEHICLE_AS_NO_LONGER_NEEDED", S((const char*)&g_tCar));
    }
    g_tCar = g_tDriver = g_tMs = 0;
}

static void ticket(int dt) {
    static const char* const kReason[] = {
        "TILANG: Ngebut, denda $500",
        "TILANG: Terobos lampu merah, denda $300",
        "TILANG: Lawan arah, denda $750",
        "TILANG: Lampu mati, denda $150",
    };
    char info[] = "DITILANG: 000";
    int n = g_tCount > 999 ? 999 : g_tCount, L = sizeof(info) - 1;
    info[L - 3] = (char)('0' + n / 100);
    info[L - 2] = (char)('0' + n / 10 % 10);
    info[L - 1] = (char)('0' + n % 10);
    text(info, 0.42f, 0.08f);

    if (g_tCar) {                    // sedang ditilang
        g_tMs += dt;
        int me = native("PLAYER_PED_ID");
        if (!native("DOES_ENTITY_EXIST", A(g_tCar)) || !native("DOES_ENTITY_EXIST", A(g_tDriver))
            || native("IS_PED_DEAD_OR_DYING", A(g_tDriver), A(1))) { releaseTicket(); return; }

        if (g_tWriting) {
            g_tWrite += dt;
            text(kReason[g_tReason], 0.38f, 0.72f);
            if (g_tWrite >= 6000) { g_tCount++; releaseTicket(); }
            return;
        }

        if (g_tMs >= 40000) { releaseTicket(); return; }   // tidak didatangi
        text("DATANGI PENGEMUDI", 0.38f, 0.77f);
        if (!native("IS_PED_IN_ANY_VEHICLE", A(me), A(0))
            && native("IS_ENTITY_AT_ENTITY", A(me), A(g_tCar), F(3.0f), F(3.0f), F(2.0f), A(0), A(1), A(0))) {
            native("SET_CURRENT_PED_WEAPON", A(me), A(native("GET_HASH_KEY", S("WEAPON_UNARMED"))), A(1));
            native("TASK_START_SCENARIO_IN_PLACE", A(me), S("WORLD_HUMAN_CLIPBOARD"), A(0), A(1));
            g_tWriting = true;
            playSound(kBiolaSedih, COUNT(kBiolaSedih));
        }
        return;
    }

    int me = native("PLAYER_PED_ID");
    if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0))) return;   // tilang sambil jalan kaki

    float at[3];
    if (!coords(0.0f, 2.0f, at)) return;
    int veh = native("GET_CLOSEST_VEHICLE", F(at[0]), F(at[1]), F(at[2]), F(8.0f), A(0), A(70));
    if (!veh || veh == g_tLast) return;
    int driver = native("GET_PED_IN_VEHICLE_SEAT", A(veh), A(-1));
    if (!driver || driver == me || native("IS_PED_DEAD_OR_DYING", A(driver), A(1))) return;

    native("DISABLE_CONTROL_ACTION", A(0), A(36), A(1));        // 36 = tombol stealth
    text("TEKAN STEALTH = TILANG", 0.40f, 0.72f);
    if (!native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(36))) return;

    native("SET_ENTITY_AS_MISSION_ENTITY", A(veh), A(1), A(1));
    native("SET_ENTITY_AS_MISSION_ENTITY", A(driver), A(1), A(1));
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(driver), A(1));
    native("SET_PED_FLEE_ATTRIBUTES", A(driver), A(0), A(0));
    native("SET_VEHICLE_FORWARD_SPEED", A(veh), F(0.0f));
    native("FREEZE_ENTITY_POSITION", A(veh), A(1));
    native("TASK_VEHICLE_TEMP_ACTION", A(driver), A(veh), A(6), A(46000));
    g_tCar = g_tLast = veh;
    g_tDriver = driver;
    g_tMs = 0;
    g_tReason = g_tCount % 4;
    playSound(kJanganBergerak, COUNT(kJanganBergerak));
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_police = g_sprintFired = false;
    g_origModel = 0;
    g_aimCount = g_aimWindow = g_cooldown = 0;
    g_wasAiming = g_wantCar = false;
    g_crim = g_blip = 0;
    g_crimeType = 1;
    g_crimeTimer = 15000;
    g_robbery = false;
    memset(g_friend, 0, sizeof(g_friend));
    g_presses = g_pressWindow = 0;
    g_wantFriends = false;
    g_last = g_sprintMs = g_jumpMs = g_flashMs = 0;
    resetMission();
    g_noWanted = false;
    g_tCar = g_tDriver = g_tMs = g_tLast = g_tCount = 0;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    int dt = g_last ? now - g_last : 0;
    g_last = now;
    if (dt < 0 || dt > 250) dt = 0;

    // control 21 = sprint, 22 = jump
    if (native("IS_CONTROL_PRESSED", A(0), A(21))) {
        g_sprintMs += dt;
        if (!g_sprintFired && g_sprintMs >= 5000) {
            g_police = g_sprintFired = true;
            resetMission();
            releaseTicket();
            g_tLast = g_tCount = 0;
            g_flashMs = 60000;
        }
    } else { g_sprintMs = 0; g_sprintFired = false; }

    if (native("IS_CONTROL_PRESSED", A(0), A(22))) {
        g_jumpMs += dt;
        if (g_jumpMs >= 4000) { g_police = false; g_flashMs = 0; }
    } else g_jumpMs = 0;

    if (g_flashMs > 0) {
        g_flashMs -= dt;
        if ((g_flashMs / 350) % 2 == 0)
            native("DRAW_RECT", F(0.88f), F(0.085f), F(0.18f), F(0.015f),
                   A(255), A(192), A(0), A(255));
    }

    if (!g_police) finishArrest(false);
    uniform();
    wanted();
    if (g_police) { mission(dt); backup(dt); crime(dt); friends(dt); ticket(dt); }
    else {
        g_wantCar = g_wasAiming = false; g_aimCount = 0;
        if (g_crim || g_robbery) endCrime();
        g_crimeTimer = 15000;
        g_wantFriends = false; g_presses = 0;
        dismissFriends();
        releaseTicket();
    }

    text("LSPatrol MOD ACTIVE - Dibuat oleh: agus", 0.68f, 0.02f);
    text(g_police ? "POLICE MODE: ON" : "POLICE MODE: OFF", 0.80f, 0.05f);
}

EXPORT void luvhub_plugin_unload() {
    finishArrest(false);
    releaseTicket();
    g_police = false;
    wanted();
    stopSound();
    g_call = nullptr;
}
