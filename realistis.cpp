// Los Santos realistis versi enteng (Snapdragon 685/855). Plugin berdiri sendiri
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

// Ubah angka di sini kalau mau
static const float WARNA = 0.45f;  // 0 = warna asli, 1 = efek penuh
static const float ENTENG = 0.8f;  // SD 685: 0.6 - 0.8, SD 855: 1.0
static const int MS_PER_MENIT = 60000;  // bawaan game 2000, makin gede makin lambat
static int g_lalu = 0, g_tabung = 0;
static const bool SENJA = false;  // true = selalu sore + jalan basah
static int g_jam = -1;
static bool g_pasang = false;

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_jam = -1;
    g_pasang = false;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    if (!g_pasang) {
        native("SET_TIMECYCLE_MODIFIER", S("cinema"));
        native("SET_TIMECYCLE_MODIFIER_STRENGTH", F(WARNA));
        g_pasang = true;
    }
    // Jam dipegang plugin biar bisa dilambatin
    int now = native("GET_GAME_TIMER");
    int dt = g_lalu ? now - g_lalu : 0;
    g_lalu = now;
    if (dt > 0 && dt < 1000) g_tabung += dt;
    native("PAUSE_CLOCK", A(1));
    if (g_tabung >= MS_PER_MENIT) { g_tabung -= MS_PER_MENIT; native("ADD_TO_CLOCK_TIME", A(0), A(1), A(0)); }
    native("SET_WANTED_LEVEL_MULTIPLIER", F(0.5f));  // polisi lebih santai
    int jam = native("GET_CLOCK_HOURS");
    if (SENJA) {
        if (jam != 18) native("SET_CLOCK_TIME", A(18), A(30), A(0));
        if (g_jam < 0) native("SET_WEATHER_TYPE_NOW_PERSIST", S("CLEARING"));
        g_jam = jam = 18;
    }

    // Kepadatan kota ngikutin jam
    float padat = 0.7f;
    if ((jam >= 7 && jam <= 9) || (jam >= 16 && jam <= 19)) padat = 1.0f;  // jam sibuk
    else if (jam >= 23 || jam <= 4) padat = 0.25f;                         // tengah malam
    padat *= ENTENG;
    native("SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", F(padat));
    native("SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", F(padat));
    native("SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", F(padat));

    // Cuaca ganti pelan-pelan tiap 3 jam game
    if (!SENJA && jam != g_jam && (g_jam < 0 || jam % 3 == 0)) {
        static const char* CUACA[] = { "CLEAR", "EXTRASUNNY", "CLOUDS", "CLEAR", "OVERCAST", "EXTRASUNNY", "FOGGY", "RAIN" };
        unsigned acak = (unsigned)native("GET_GAME_TIMER") / 7;
        native("SET_WEATHER_TYPE_OVERTIME_PERSIST", S(CUACA[acak % 8]), F(60.0f));
    }
    g_jam = jam;
}

EXPORT void luvhub_plugin_unload() {
    if (g_call) {
        native("CLEAR_TIMECYCLE_MODIFIER");
        native("CLEAR_WEATHER_TYPE_PERSIST");
        native("PAUSE_CLOCK", A(0));
        native("SET_WANTED_LEVEL_MULTIPLIER", F(1.0f));
    }
    g_call = nullptr;
}
