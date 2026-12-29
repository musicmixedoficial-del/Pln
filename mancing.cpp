// Mancing LuvHub: ide dari Mancing DHET, kode ditulis baru
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

static void rect(float x, float y, float w, float h, int r, int g, int b, int a) {  // x,y = pojok kiri atas
    native("DRAW_RECT", F(x + w / 2), F(y + h / 2), F(w), F(h), A(r), A(g), A(b), A(a));
}
static void tulis(const char* s, float x, float y, float skala) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(0.0f), F(skala));
    native("SET_TEXT_COLOUR", A(255), A(255), A(255), A(255));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

struct Ikan { const char* nama; int harga, peluang; };
static const Ikan IKAN[] = { {"Sendal Jepit",1,15}, {"Teri",5,30}, {"Lele",20,25}, {"Kakap",60,18}, {"Tuna",150,9}, {"HIU!!",500,3} };
static const float DERMAGA[3] = { -1850.0f, -1248.0f, 8.6f };

enum Fase { SANTAI, NUNGGU, NYANGKUT };
static Fase fase = SANTAI;
static int last = 0, waktu = 0, msgMs = 0, jumlah = 0, nilai = 0;
static unsigned acak = 1;
static char pesan[96];

static int rnd(int n) { acak = acak * 1103515245u + 12345u; return (int)((acak >> 16) % n); }

// Animasi + pancingan bawaan game
static void pose(bool mancing) {
    int me = native("PLAYER_PED_ID");
    if (mancing) native("TASK_START_SCENARIO_IN_PLACE", A(me), S("WORLD_HUMAN_STAND_FISHING"), A(0), A(1));
    else native("CLEAR_PED_TASKS", A(me));
}

static int blip = 0;
static void pasangBlip() {
    if (blip && (native("DOES_BLIP_EXIST", A(blip)) & 0xff)) return;
    blip = native("ADD_BLIP_FOR_COORD", F(DERMAGA[0]), F(DERMAGA[1]), F(DERMAGA[2]));
    native("SET_BLIP_SPRITE", A(blip), A(356));   // jangkar/dermaga
    native("SET_BLIP_COLOUR", A(blip), A(3));
}

// ===== GRAFIK =====
static int tangkapan = -1;
static const int WARNA[][3] = { {150,105,70}, {170,200,215}, {110,120,90}, {225,90,80}, {60,100,200}, {120,130,145} };

static void panel(const char* isi, float sisa, int r, int g, int b) {  // sisa 0..1, <0 = tanpa bar
    rect(0.35f, 0.74f, 0.30f, 0.115f, 15, 20, 30, 210);
    rect(0.35f, 0.74f, 0.30f, 0.038f, r, g, b, 255);
    tulis("MANCING", 0.36f, 0.741f, 0.45f);
    tulis(isi, 0.36f, 0.785f, 0.42f);
    if (sisa < 0) return;
    rect(0.36f, 0.832f, 0.28f, 0.012f, 255, 255, 255, 50);
    rect(0.36f, 0.832f, 0.28f * (sisa > 1 ? 1 : sisa), 0.012f, r, g, b, 255);
}

static void gambarIkan(int i, float x, float y) {
    const int* c = WARNA[i];
    if (i == 0) {                                    // sendal jepit
        rect(x + 0.025f, y, 0.04f, 0.11f, c[0], c[1], c[2], 255);
        rect(x + 0.030f, y + 0.02f, 0.012f, 0.012f, 40, 90, 200, 255);
        rect(x + 0.048f, y + 0.02f, 0.012f, 0.012f, 40, 90, 200, 255);
        rect(x + 0.041f, y + 0.032f, 0.008f, 0.035f, 40, 90, 200, 255);
        return;
    }
    rect(x + 0.020f, y + 0.035f, 0.070f, 0.050f, c[0], c[1], c[2], 255);   // badan
    rect(x + 0.032f, y + 0.022f, 0.045f, 0.076f, c[0], c[1], c[2], 255);
    rect(x + 0.090f, y + 0.048f, 0.010f, 0.024f, c[0], c[1], c[2], 255);   // moncong
    rect(x + 0.008f, y + 0.045f, 0.012f, 0.030f, c[0], c[1], c[2], 255);   // ekor
    rect(x, y + 0.022f, 0.010f, 0.076f, c[0], c[1], c[2], 255);
    rect(x + 0.040f, y + 0.075f, 0.040f, 0.018f, 255, 255, 255, 110);      // perut
    rect(x + 0.076f, y + 0.045f, 0.008f, 0.016f, 10, 10, 10, 255);         // mata
    if (i == 5) rect(x + 0.050f, y - 0.008f, 0.014f, 0.032f, c[0], c[1], c[2], 255);  // sirip hiu
}

static void kartu(int i) {
    char t[64];
    rect(0.41f, 0.22f, 0.18f, 0.27f, 15, 20, 30, 220);
    rect(0.41f, 0.22f, 0.18f, 0.045f, 40, 150, 90, 255);
    tulis("DAPET!", 0.475f, 0.224f, 0.5f);
    gambarIkan(i, 0.45f, 0.29f);
    snprintf(t, sizeof(t), "%s  $%d", IKAN[i].nama, IKAN[i].harga);
    tulis(t, 0.43f, 0.43f, 0.5f);
}

static bool jual() {
    int me = native("PLAYER_PED_ID");
    int model = native("GET_ENTITY_MODEL", A(me));
    const char* nama[] = { "player_zero", "player_one", "player_two" };
    const char* stat[] = { "SP0_TOTAL_CASH", "SP1_TOTAL_CASH", "SP2_TOTAL_CASH" };
    for (int k = 0; k < 3; k++) {
        if (model != native("GET_HASH_KEY", S(nama[k]))) continue;
        int h = native("GET_HASH_KEY", S(stat[k]));
        static int uang;
        uang = 0;
        native("STAT_GET_INT", A(h), (uint64_t)(uintptr_t)&uang, A(-1));
        native("STAT_SET_INT", A(h), A(uang + nilai), A(1));
        return true;
    }
    return false;
}

static float jarakDermaga() {
    const uint64_t in[] = { A(native("PLAYER_PED_ID")), F(0.0f), F(0.0f), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return 1e9f;
    float p[3];
    for (int i = 0; i < 3; i++) memcpy(&p[i], &out[i], 4);
    float x = p[0] - DERMAGA[0], y = p[1] - DERMAGA[1];
    return sqrtf(x * x + y * y);
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    fase = SANTAI;
    last = waktu = msgMs = 0;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    int dt = last ? now - last : 0;
    last = now;
    if (dt < 0 || dt > 250) dt = 0;
    static int blipMs = 0;
    if ((blipMs -= dt) <= 0) { pasangBlip(); blipMs = 3000; }
    if (msgMs > 0) { msgMs -= dt; if (tangkapan >= 0) kartu(tangkapan); else tulis(pesan, 0.36f, 0.14f, 0.55f); }
    else tangkapan = -1;

    int me = native("PLAYER_PED_ID");
    bool diKendaraan = (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) != 0;
    float d = jarakDermaga();
    bool bisa = !diKendaraan && (d < 80 || (native("IS_ENTITY_IN_WATER", A(me)) & 0xff));
    if (!bisa) { if (fase != SANTAI) pose(false); fase = SANTAI; return; }

    bool diJual = d < 8 && jumlah > 0 && fase == SANTAI;
    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
    bool tekan = (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27)) & 0xff) != 0;

    if (fase == SANTAI) {
        char t[96];
        if (diJual) snprintf(t, sizeof(t), "Tombol HP = jual %d ikan ($%d)", jumlah, nilai);
        else snprintf(t, sizeof(t), "Tombol HP = MANCING  (ikan: %d)", jumlah);
        panel(t, -1, 30, 130, 210);
        if (!tekan) return;
        if (diJual) {
            tangkapan = -1;
            if (jual()) { snprintf(pesan, sizeof(pesan), "Kejual, dapet $%d", nilai); jumlah = nilai = 0; }
            else snprintf(pesan, sizeof(pesan), "Jualnya pake Michael, Franklin, atau Trevor");
            msgMs = 3000;
        } else {
            acak ^= (unsigned)now;
            fase = NUNGGU; waktu = 5000 + rnd(10000); tangkapan = -1; msgMs = 0; pose(true);
        }
    } else if (fase == NUNGGU) {
        waktu -= dt;
        panel("Nunggu ikan... (HP = batal)", 1.0f - waktu / 15000.0f, 30, 130, 210);
        if (tekan) { fase = SANTAI; pose(false); }
        else if (waktu <= 0) { fase = NYANGKUT; waktu = 2000; }
    } else {
        waktu -= dt;
        panel("STRIKE!! Pencet HP sekarang!", waktu / 2000.0f, 230, 80, 40);
        if (tekan) {
            int r = rnd(100), i = 0;
            while (r >= IKAN[i].peluang) r -= IKAN[i++].peluang;
            jumlah++; nilai += IKAN[i].harga;
            tangkapan = i;
            msgMs = 3000; fase = SANTAI; pose(false);
        } else if (waktu <= 0) {
            tangkapan = -1; snprintf(pesan, sizeof(pesan), "Yah lepas, telat narik");
            msgMs = 3000; fase = SANTAI; pose(false);
        }
    }
}

EXPORT void luvhub_plugin_unload() {
    static int h;
    h = blip;
    if (h) native("REMOVE_BLIP", (uint64_t)(uintptr_t)&h);
    blip = 0;
    g_call = nullptr;
}
