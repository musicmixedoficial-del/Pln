// LSPatrol V6 - call convention taken from the working Gore.so
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

#define EXPORT extern "C" __attribute__((visibility("default")))

typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);

static CallNative g_call = nullptr;
static bool g_police = false, g_sprintFired = false;
static int g_last = 0, g_sprintMs = 0, g_jumpMs = 0, g_flashMs = 0;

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

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_police = g_sprintFired = false;
    g_last = g_sprintMs = g_jumpMs = g_flashMs = 0;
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

    text("LSPatrol MOD ACTIVE - Dibuat oleh: Agus", 0.68f, 0.02f);
    text(g_police ? "POLICE MODE: ON" : "POLICE MODE: OFF", 0.80f, 0.05f);
}

EXPORT void luvhub_plugin_unload() {
    g_call = nullptr;
    g_police = false;
}
