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
static void* g_audio = nullptr;      // libaaudio.so
static void* g_stream = nullptr;
static int g_pos = 0;
static const int kSamples = (int)(sizeof(kLoAwas) / sizeof(kLoAwas[0]));

static int onAudio(void*, void*, void* out, int32_t frames) {
    int16_t* o = (int16_t*)out;
    for (int i = 0; i < frames; i++) o[i] = g_pos < kSamples ? kLoAwas[g_pos++] : 0;
    return g_pos < kSamples ? 0 : 1;   // 0 = lanjut, 1 = berhenti
}

template <typename T> static T sym(const char* n) { return (T)dlsym(g_audio, n); }

static void stopSound() {
    if (g_stream) sym<int (*)(void*)>("AAudioStream_close")(g_stream);
    g_stream = nullptr;
}

static void playSound() {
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
    playSound();
    g_target = g_holdMs = 0;
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_police = g_sprintFired = false;
    g_last = g_sprintMs = g_jumpMs = g_flashMs = 0;
    resetMission();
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

    if (g_police) mission(dt);
    else finishArrest(false);

    text("LSPatrol MOD ACTIVE - Dibuat oleh: Agus", 0.68f, 0.02f);
    text(g_police ? "POLICE MODE: ON" : "POLICE MODE: OFF", 0.80f, 0.05f);
}

EXPORT void luvhub_plugin_unload() {
    finishArrest(false);
    stopSound();
    g_call = nullptr;
    g_police = false;
}
