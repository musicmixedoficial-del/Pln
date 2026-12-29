// Mancing LuvHub: ide dari Mancing DHET, kode ditulis baru
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "suara.h"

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
static const float DERMAGA[3] = { -1850.0f, -1248.0f, 8.6f };   // Del Perro, sekalian tempat jual
// tambah titik sendiri di sini: {x, y, z}
static const float SPOT[][3] = { {-1850,-1248,8.6f}, {-3426,968,8.3f}, {-278,6638,7.5f}, {1302,4226,33.9f}, {-1612,5262,3.9f}, {3807,4478,4.0f}, {15,-2760,6.0f} };

enum Fase { SANTAI, LEMPAR, NUNGGU, NYANGKUT };
static float tenaga = 0, arah = 1, tarik = 0;
static int ikanIni = 0;
static Fase fase = SANTAI;
static int last = 0, waktu = 0, msgMs = 0, jumlah = 0, nilai = 0;
static unsigned acak = 1;
static char pesan[96];

static int rnd(int n) { acak = acak * 1103515245u + 12345u; return (int)((acak >> 16) % n); }

// Animasi + pancingan bawaan game
static int batang = 0;   // objek pancingan di tangan
static void buangPancing() {
    static int h;
    h = batang;
    if (h) native("DELETE_OBJECT", (uint64_t)(uintptr_t)&h);
    batang = 0;
}
// dipanggil tiap frame pas mancing: model bisa butuh beberapa frame buat ke-load
static void pegangPancing() {
    if (batang && (native("DOES_ENTITY_EXIST", A(batang)) & 0xff)) return;
    int model = native("GET_HASH_KEY", S("prop_fishing_rod_01"));
    native("REQUEST_MODEL", A(model));
    if (!(native("HAS_MODEL_LOADED", A(model)) & 0xff)) return;
    int me = native("PLAYER_PED_ID");
    batang = native("CREATE_OBJECT", A(model), F(0), F(0), F(0), A(0), A(0), A(0));
    if (!batang) return;
    int tulang = native("GET_PED_BONE_INDEX", A(me), A(60309));   // tangan kiri
    native("ATTACH_ENTITY_TO_ENTITY", A(batang), A(me), A(tulang), F(0), F(0), F(0), F(0), F(0), F(0),
        A(1), A(0), A(0), A(0), A(2), A(1));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
}

static void pose(bool mancing) {
    if (!mancing) buangPancing();
    int me = native("PLAYER_PED_ID");
    if (mancing) native("REQUEST_ANIM_DICT", S("mp_facial"));
    if (mancing) native("TASK_START_SCENARIO_IN_PLACE", A(me), S("WORLD_HUMAN_STAND_FISHING"), A(0), A(1));
    else native("CLEAR_PED_TASKS", A(me));
}

static const float TOKO[][2] = { {25.7f,-1347.3f}, {-48.5f,-1757.5f}, {-707.5f,-914.3f}, {373.9f,325.6f}, {1961.5f,3740.7f}, {1729.2f,6414.1f} };
static int blip = 0;
static void pasangBlip() {
    if (blip && (native("DOES_BLIP_EXIST", A(blip)) & 0xff)) return;
    blip = native("ADD_BLIP_FOR_COORD", F(DERMAGA[0]), F(DERMAGA[1]), F(DERMAGA[2]));
    native("SET_BLIP_SPRITE", A(blip), A(356));   // jangkar/dermaga
    native("SET_BLIP_COLOUR", A(blip), A(3));
    for (int i = 1; i < (int)(sizeof(SPOT) / sizeof(SPOT[0])); i++) {
        int b = native("ADD_BLIP_FOR_COORD", F(SPOT[i][0]), F(SPOT[i][1]), F(SPOT[i][2]));
        native("SET_BLIP_SPRITE", A(b), A(356));
        native("SET_BLIP_COLOUR", A(b), A(3));
    }
    for (const auto& t : TOKO) {
        int b = native("ADD_BLIP_FOR_COORD", F(t[0]), F(t[1]), F(30.0f));
        native("SET_BLIP_SPRITE", A(b), A(52));
        native("SET_BLIP_COLOUR", A(b), A(2));
    }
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

// ===== PANCINGAN =====
static const int HARGA_JORAN = 50;
static int joran = 0, jatuhMs = 0;
static char path[256];
static bool suaraOk = false;

static void simpan() { FILE* f = fopen(path, "w"); if (f) { fprintf(f, "%d", joran); fclose(f); } }
static void muatData() {
    char pkg[128] = {0};
    FILE* f = fopen("/proc/self/cmdline", "r");
    if (f) { fread(pkg, 1, sizeof(pkg) - 1, f); fclose(f); }
    snprintf(path, sizeof(path), "/data/data/%s/files/mancing_joran.txt", pkg);
    joran = 0;
    if ((f = fopen(path, "r"))) { if (fscanf(f, "%d", &joran) != 1) joran = 0; fclose(f); }
}

// true kalo uang cukup dan udah dipotong
static bool bayar(int harga) {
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
        if (uang < harga) return false;
        native("STAT_SET_INT", A(h), A(uang - harga), A(1));
        return true;
    }
    return false;
}

static bool diToko() {
    const uint64_t in[] = { A(native("PLAYER_PED_ID")), F(0.0f), F(0.0f), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return false;
    float p[2];
    for (int i = 0; i < 2; i++) memcpy(&p[i], &out[i], 4);
    for (const auto& t : TOKO)
        if ((p[0] - t[0]) * (p[0] - t[0]) + (p[1] - t[1]) * (p[1] - t[1]) < 16) return true;
    return false;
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

static float dekatSpot = 1e9f;   // jarak ke spot mancing terdekat
static float jarakDermaga() {
    const uint64_t in[] = { A(native("PLAYER_PED_ID")), F(0.0f), F(0.0f), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return 1e9f;
    float p[3];
    for (int i = 0; i < 3; i++) memcpy(&p[i], &out[i], 4);
    dekatSpot = 1e9f;
    for (const auto& t : SPOT) {
        float dx = p[0] - t[0], dy = p[1] - t[1], j = sqrtf(dx * dx + dy * dy);
        if (j < dekatSpot) dekatSpot = j;
    }
    float x = p[0] - DERMAGA[0], y = p[1] - DERMAGA[1];
    return sqrtf(x * x + y * y);
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    muatData();
    char file[280];
    snprintf(file, sizeof(file), "%s.mp3", path);
    suaraOk = siapinSuara(file);
    fase = SANTAI;
    last = waktu = msgMs = jatuhMs = 0;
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
    // beli pancingan di minimarket
    if (!joran && !diKendaraan && diToko()) {
        native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
        panel("Tombol HP = beli pancingan ($50)", -1, 30, 130, 210);
        if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27)) & 0xff) {
            tangkapan = -1;
            if (bayar(HARGA_JORAN)) { joran = 1; simpan(); snprintf(pesan, sizeof(pesan), "Pancingan kebeli"); }
            else snprintf(pesan, sizeof(pesan), "Duit kurang (belanja pake Michael, Franklin, Trevor)");
            msgMs = 3000;
        }
        return;
    }

    float d = jarakDermaga();
    bool bisa = !diKendaraan && (dekatSpot < 60 || (native("IS_ENTITY_IN_WATER", A(me)) & 0xff));
    if (!bisa) { if (fase != SANTAI) pose(false); fase = SANTAI; return; }

    bool diJual = d < 8 && jumlah > 0 && fase == SANTAI;
    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
    bool tekan = (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27)) & 0xff) != 0;

    if (!joran && !diJual) { panel("Gak punya pancingan! Beli di minimarket", -1, 230, 80, 40); return; }

    if ((fase == NUNGGU || fase == NYANGKUT) && jatuhMs <= 0) pegangPancing();

    // jatuh pas lagi mancing: balik lagi 2 detik kemudian
    if (fase != SANTAI) {
        if (native("IS_PED_RAGDOLL", A(me)) & 0xff) { jatuhMs = 2000; buangPancing(); }
        if (jatuhMs > 0) {
            jatuhMs -= dt;
            panel("Pancingan jatuh, tunggu...", jatuhMs / 2000.0f, 230, 80, 40);
            if (jatuhMs <= 0) { pose(true); fase = NUNGGU; waktu = 5000 + rnd(10000); }
            return;
        }
    }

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
            fase = LEMPAR; tenaga = 0; arah = 1; tangkapan = -1; msgMs = 0;
        }
    } else if (fase == LEMPAR) {
        tenaga += arah * dt / 900.0f;
        if (tenaga >= 1) { tenaga = 1; arah = -1; }
        if (tenaga <= 0) { tenaga = 0; arah = 1; }
        panel("HP = lempar! Pas penuh = PERFECT", tenaga, 60, 180, 90);
        if (tekan) {
            bool pas = tenaga > 0.85f;
            fase = NUNGGU; pose(true);
            waktu = (pas ? 2000 : 7000 - (int)(tenaga * 3000)) + rnd(4000);
            snprintf(pesan, sizeof(pesan), pas ? "PERFECT!" : "Kelempar"); msgMs = 1500;
        }
    } else if (fase == NUNGGU) {
        waktu -= dt;
        panel("Nunggu ikan... (HP = batal)", 1.0f - waktu / 15000.0f, 30, 130, 210);
        if (tekan) { fase = SANTAI; pose(false); }
        else if (waktu <= 0) {
            int r = rnd(100), i = 0;
            while (r >= IKAN[i].peluang) r -= IKAN[i++].peluang;
            ikanIni = i; tarik = 0.25f; fase = NYANGKUT; waktu = 6000;
        }
    } else {
        // spam HP sampe bar penuh; ikan mahal lebih ngelawan
        static const float LAWAN[] = { 0.05f, 0.08f, 0.14f, 0.22f, 0.30f, 0.40f };
        waktu -= dt;
        tarik -= LAWAN[ikanIni] * dt / 1000.0f;
        if (tarik < 0) tarik = 0;
        if (tekan) tarik += 0.09f;
        tulis("!", 0.495f, 0.28f, 1.6f);
        char t[64];
        snprintf(t, sizeof(t), "SPAM HP!! Tarik!  (%d detik)", waktu / 1000 + 1);
        panel(t, tarik, 230, 80, 40);
        if (tarik >= 1) {
            int i = ikanIni;
            jumlah++; nilai += IKAN[i].harga;
            tangkapan = i;
            msgMs = 3000; fase = SANTAI; pose(false);
        } else if (waktu <= 0) {
            tangkapan = -1;
            ngomong();
            native("REQUEST_ANIM_DICT", S("mp_facial"));
            native("PLAY_FACIAL_ANIM", A(me), S("mic_chatter"), S("mp_facial"));
            if (rnd(100) < 25) { joran = 0; simpan(); snprintf(pesan, sizeof(pesan), "Pancingan ilang ditarik ikan!"); }
            else snprintf(pesan, sizeof(pesan), "Yah lepas, telat narik");
            if (!suaraOk) snprintf(pesan, sizeof(pesan), "SUARA GAGAL, tahap %d", tahapSuara);
            msgMs = 3000; fase = SANTAI; pose(false);
        }
    }
}

EXPORT void luvhub_plugin_unload() {
    static int h;
    h = blip;
    if (h) native("REMOVE_BLIP", (uint64_t)(uintptr_t)&h);
    blip = 0;
    buangPancing();
    matiinSuara();
    g_call = nullptr;
}
