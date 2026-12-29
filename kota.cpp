// Kota hidup: warga beraktivitas, polisi adil, samaran. Plugin berdiri sendiri
#include <stdint.h>
#include <string.h>
#include <stdio.h>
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

static void teks(const char* s, float x, float y, int r, int g, int b) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(0.4f), F(0.4f));
    native("SET_TEXT_COLOUR", A(r), A(g), A(b), A(255));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

struct Warga { const char* model; const char* kegiatan; };
static const Warga WARGA[] = {
    { "s_m_y_construct_01", "WORLD_HUMAN_HAMMERING" },         // tukang
    { "a_m_y_runner_01",    "WORLD_HUMAN_JOG_STANDING" },      // jogging
    { "s_m_y_xmech_01",     "WORLD_HUMAN_VEHICLE_MECHANIC" },  // montir
    { "a_f_y_beach_01",     "WORLD_HUMAN_HANG_OUT_STREET" },   // pacaran (cewek)
    { "a_m_y_beach_01",     "WORLD_HUMAN_HANG_OUT_STREET" },   // pacaran (cowok)
};
static const int ADA = 5;
static int g_ped[ADA] = {0}, g_umur[ADA] = {0};
static bool g_samaran = false, g_buronan = false;
static int g_ketuk = 0;

static bool posisi(int ent, float depan, float samping, float* p) {
    const uint64_t in[] = { A(ent), F(samping), F(depan), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&p[i], &out[i], 4);
    return true;
}

static void isiWarga(int me, int now) {
    for (int i = 0; i < ADA; i++) {
        if (g_ped[i] && now - g_umur[i] > 90000) {  // 90 detik, terus diganti baru
            native("SET_ENTITY_AS_NO_LONGER_NEEDED", (uint64_t)(uintptr_t)&g_ped[i]);
            g_ped[i] = 0;
        }
        if (g_ped[i]) continue;
        // Tukang (0) cuma muncul di proyek, pas pemain lagi di dekatnya
        static const float PROYEK[3] = { -97.0f, -1014.0f, 27.3f };  // ganti kalau mau pindah
        if (i == 0) {
            float aku[3];
            if (!posisi(me, 0, 0, aku)) continue;
            float dx = aku[0] - PROYEK[0], dy = aku[1] - PROYEK[1];
            if (dx * dx + dy * dy > 100.0f * 100.0f) continue;
        }
        int model = native("GET_HASH_KEY", S(WARGA[i].model));
        native("REQUEST_MODEL", A(model));
        if (!(native("HAS_MODEL_LOADED", A(model)) & 0xff)) continue;
        float p[3];
        // pasangan (3 dan 4) ditaruh sebelahan
        if (i == 0) memcpy(p, PROYEK, sizeof(p));
        else {
        if (!posisi(me, i >= 3 ? 25.0f : 18.0f + i * 6, i >= 3 ? 6.0f + (i - 3) : -8.0f + i * 5, p)) continue;
        uint64_t aman[3] = {0};
        if (native("GET_SAFE_COORD_FOR_PED", F(p[0]), F(p[1]), F(p[2]), A(1), (uint64_t)(uintptr_t)aman, A(16)) & 0xff)
            for (int k = 0; k < 3; k++) memcpy(&p[k], &aman[k], 4);
        }
        g_ped[i] = native("CREATE_PED", A(4), A(model), F(p[0]), F(p[1]), F(p[2]), F(i == 3 ? 270.0f : 90.0f), A(0), A(0));
        native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
        if (g_ped[i]) native("TASK_START_SCENARIO_IN_PLACE", A(g_ped[i]), S(WARGA[i].kegiatan), A(0), A(1));
        g_umur[i] = now;
    }
}

static bool adaPolisi(int me, float jarak) {
    float p[3];
    if (!posisi(me, 0, 0, p)) return false;
    return native("IS_COP_PED_IN_AREA_3D", F(p[0] - jarak), F(p[1] - jarak), F(p[2] - 10), F(p[0] + jarak), F(p[1] + jarak), F(p[2] + 10)) & 0xff;
}

static void setBintang(int pl, int n) {
    native("SET_PLAYER_WANTED_LEVEL", A(pl), A(n), A(0));
    native("SET_PLAYER_WANTED_LEVEL_NOW", A(pl), A(0));
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    int now = native("GET_GAME_TIMER");
    static int cek = 0;
    if (now - cek > 1000) { cek = now; isiWarga(me, now); }

    // Jongkok (36) 2x cepat = pakai / lepas samaran
    if (native("IS_CONTROL_JUST_PRESSED", A(0), A(36)) & 0xff) {
        if (g_ketuk && now - g_ketuk < 600) {
            g_ketuk = 0;
            g_samaran = !g_samaran;
            if (g_samaran) native("SET_PED_RANDOM_COMPONENT_VARIATION", A(me), A(0));
            else native("SET_PED_DEFAULT_COMPONENT_VARIATION", A(me));
        } else g_ketuk = now;
    }

    int bintang = native("GET_PLAYER_WANTED_LEVEL", A(pl));
    // Berantem di deket polisi = minimal bintang 2 (polisi langsung nembak)
    if (bintang < 2 && (native("IS_PED_IN_MELEE_COMBAT", A(me)) & 0xff) && adaPolisi(me, 30)) {
        setBintang(pl, 2);
        bintang = 2;
    }
    if (bintang > 0 && !g_samaran) g_buronan = true;  // muka lu kerekam
    // Ganti samaran pas gak ada polisi deket = lolos
    if (bintang > 0 && g_samaran && !adaPolisi(me, 40)) setBintang(pl, 0);
    // Buronan ketemu polisi tanpa samaran = dikenali
    static int kenal = 0;
    if (bintang == 0 && g_buronan && !g_samaran && now - kenal > 60000 && adaPolisi(me, 8)) {
        kenal = now;
        g_buronan = false;
        setBintang(pl, 1);
    }

    if (g_samaran) teks("SAMARAN", 0.86f, 0.16f, 120, 220, 120);
    else if (g_buronan) teks("WAJAH DIKENALI", 0.86f, 0.16f, 255, 90, 60);
}

EXPORT void luvhub_plugin_unload() {
    g_call = nullptr;
}
