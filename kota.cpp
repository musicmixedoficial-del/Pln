// Pln: kota hidup + grafik realistis dalam satu plugin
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

static bool g_samaran = false, g_buronan = false;
static int g_ketuk = 0;

static bool posisi(int ent, float depan, float samping, float* p) {
    const uint64_t in[] = { A(ent), F(samping), F(depan), F(0.0f) };
    uint64_t out[8] = {0};
    if (!g_call("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&p[i], &out[i], 4);
    return true;
}

// gaya: skenario GTA, "" = jalan-jalan, "BERANTEM" = lawan warga sebelumnya
struct Orang { const char* model; const char* gaya; float dx, dy; };
struct Tempat { float x, y, z; int n; Orang o[10]; };
static const Tempat TEMPAT[] = {
    { -1368.0f, -1520.0f, 4.4f, 8, {   // pantai Vespucci
        { "a_f_y_beach_01", "WORLD_HUMAN_SUNBATHE_BACK", 0, 0 },
        { "a_m_y_sunbathe_01", "WORLD_HUMAN_SUNBATHE", 3, 1 },
        { "a_f_m_beach_01", "WORLD_HUMAN_SUNBATHE", -4, 3 },
        { "a_m_y_beach_01", "WORLD_HUMAN_SUNBATHE_BACK", 6, -4 },
        { "a_f_y_beach_01", "WORLD_HUMAN_HANG_OUT_STREET", 9, 5 },
        { "a_m_y_beach_01", "WORLD_HUMAN_HANG_OUT_STREET", 10, 5 },
        { "a_m_y_beach_01", "", -8, -6 },
        { "a_f_y_beach_01", "", 12, -8 } } },
    { -1388.0f, -586.0f, 30.2f, 6, {   // depan klub Bahama Mamas
        { "a_f_y_hipster_01", "WORLD_HUMAN_PARTYING", 0, 0 },
        { "a_m_y_hipster_01", "WORLD_HUMAN_PARTYING", 1.5f, 0 },
        { "a_f_y_hipster_01", "WORLD_HUMAN_PARTYING", -2, 1 },
        { "a_m_y_downtown_01", "WORLD_HUMAN_DRINKING", 3, -2 },
        { "a_f_y_hipster_01", "WORLD_HUMAN_HANG_OUT_STREET", -4, -2 },
        { "a_m_y_hipster_01", "WORLD_HUMAN_SMOKING", -5, -2 } } },
    { 26.0f, -1347.0f, 29.5f, 3, {     // toko 24/7 Strawberry
        { "a_m_y_genstreet_01", "WORLD_HUMAN_SEAT_WALL_EATING", 0, 0 },   // jomblo
        { "a_f_y_hipster_01", "WORLD_HUMAN_HANG_OUT_STREET", 2, -1 },    // pacaran
        { "a_m_y_business_01", "WORLD_HUMAN_HANG_OUT_STREET", 3, -1 } } },
    { 110.0f, -1055.0f, 29.2f, 4, {    // berantem di pinggir jalan
        { "g_m_y_ballasout_01", "", 0, 0 },
        { "g_m_y_famca_01", "BERANTEM", 2, 0 },
        { "a_m_y_downtown_01", "WORLD_HUMAN_STAND_MOBILE", 8, 3 },
        { "a_m_y_genstreet_01", "WORLD_HUMAN_CHEERING", 5, 4 } } },
    { -97.0f, -1014.0f, 27.3f, 3, {    // proyek
        { "s_m_y_construct_01", "WORLD_HUMAN_HAMMERING", 0, 0 },
        { "s_m_y_construct_01", "WORLD_HUMAN_WELDING", 3, 2 },
        { "s_m_y_construct_01", "WORLD_HUMAN_SMOKING", -3, 2 } } },
    { -1201.0f, -1568.0f, 4.6f, 3, {   // gym pantai (Muscle Sands)
        { "a_m_y_musclbeac_01", "WORLD_HUMAN_MUSCLE_FREE_WEIGHTS", 3, 2 },
        { "a_m_y_musclbeac_02", "WORLD_HUMAN_PUSH_UPS", -3, 2 },
        { "a_f_y_fitness_01", "WORLD_HUMAN_SIT_UPS", 4, -3 } } },
    { 34.0f, -1350.0f, 29.3f, 3, {     // warung kaki lima: abang + pembeli nongkrong
        { "a_m_m_eastsa_01", "WORLD_HUMAN_STAND_IMPATIENT", 0, 0 },
        { "a_m_y_genstreet_01", "WORLD_HUMAN_SMOKING", 2, -2 },
        { "a_m_m_eastsa_02", "WORLD_HUMAN_DRINKING", -2, -2 } } },
};
static const int JML = sizeof(TEMPAT) / sizeof(TEMPAT[0]);
static int g_ped[JML][10] = {{0}};
static const int ADA_MOBIL = 6;
static int g_mobil[ADA_MOBIL] = {0}, g_supir[ADA_MOBIL] = {0};

static void lepas(int& ent) {
    if (ent) native("SET_ENTITY_AS_NO_LONGER_NEEDED", (uint64_t)(uintptr_t)&ent);
    ent = 0;
}

static float jarak2(const float* p, float x, float y) {
    return (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y);
}

static int muat(const char* nama) {
    int model = native("GET_HASH_KEY", S(nama));
    native("REQUEST_MODEL", A(model));
    return (native("HAS_MODEL_LOADED", A(model)) & 0xff) ? model : 0;
}

static void isiWarga(int me) {
    float aku[3];
    if (!posisi(me, 0, 0, aku)) return;
    for (int t = 0; t < JML; t++) {
        const Tempat& T = TEMPAT[t];
        float d = jarak2(aku, T.x, T.y);
        if (d > 150.0f * 150.0f) { for (int i = 0; i < T.n; i++) lepas(g_ped[t][i]); continue; }
        if (d > 110.0f * 110.0f) continue;
        for (int i = 0; i < T.n; i++) {
            const Orang& o = T.o[i];
            if (g_ped[t][i]) continue;
            // cari tanah dulu biar gak ngambang; kalau belum ke-load, coba lagi nanti
            float x = T.x + o.dx, y = T.y + o.dy;
            uint64_t tanah[1] = {0};
            if (!(native("GET_GROUND_Z_FOR_3D_COORD", F(x), F(y), F(T.z + 1.5f), (uint64_t)(uintptr_t)tanah, A(0), A(0)) & 0xff)) continue;
            float z; memcpy(&z, tanah, 4);
            int model = muat(o.model);
            if (!model) continue;
            int ped = native("CREATE_PED", A(4), A(model), F(x), F(y), F(z), F(i * 70.0f), A(0), A(0));
            native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
            g_ped[t][i] = ped;
            if (!ped) continue;
            if (!strcmp(o.gaya, "BERANTEM")) {
                if (i && g_ped[t][i - 1]) {
                    native("TASK_COMBAT_PED", A(ped), A(g_ped[t][i - 1]), A(0), A(16));
                    native("TASK_COMBAT_PED", A(g_ped[t][i - 1]), A(ped), A(0), A(16));
                }
            } else if (!o.gaya[0]) native("TASK_WANDER_STANDARD", A(ped), F(10.0f), A(10));
            else native("TASK_START_SCENARIO_IN_PLACE", A(ped), S(o.gaya), A(0), A(1));
        }
    }
}

// Tambah mobil berjalan di jalan sekitar (termasuk tol), satu per detik
static void isiMobil(int me, int now) {
    static const char* MOBIL[] = { "faggio2", "faggio2", "pcj", "faggio2", "sanchez", "asea" };
    float aku[3];
    if (!posisi(me, 0, 0, aku)) return;
    for (int i = 0; i < ADA_MOBIL; i++) {
        if (g_mobil[i]) {
            float m[3];
            if (!posisi(g_mobil[i], 0, 0, m) || jarak2(aku, m[0], m[1]) > 250.0f * 250.0f) {
                lepas(g_supir[i]);
                lepas(g_mobil[i]);
            }
            continue;
        }
        float p[3];
        if (!posisi(me, 90.0f + i * 10, (i % 2) ? 20.0f : -20.0f, p)) return;
        uint64_t titik[3] = {0}, arah[1] = {0}, jalur[1] = {0};
        if (!(native("GET_NTH_CLOSEST_VEHICLE_NODE_WITH_HEADING", F(p[0]), F(p[1]), F(p[2]), A(1 + i % 3),
                     (uint64_t)(uintptr_t)titik, (uint64_t)(uintptr_t)arah, (uint64_t)(uintptr_t)jalur, A(1), F(3.0f), F(0.0f)) & 0xff)) return;
        float n[3], h;
        for (int k = 0; k < 3; k++) memcpy(&n[k], &titik[k], 4);
        memcpy(&h, arah, 4);
        if (jarak2(aku, n[0], n[1]) < 50.0f * 50.0f) return;
        if (native("IS_ANY_VEHICLE_NEAR_POINT", F(n[0]), F(n[1]), F(n[2]), F(8.0f)) & 0xff) return;
        int mv = muat(MOBIL[(now / 1000 + i) % 6]), ms = muat("a_m_y_genstreet_01");
        if (!mv || !ms) return;
        g_mobil[i] = native("CREATE_VEHICLE", A(mv), F(n[0]), F(n[1]), F(n[2]), F(h), A(0), A(0), A(0));
        if (g_mobil[i]) {
            native("SET_VEHICLE_ON_GROUND_PROPERLY", A(g_mobil[i]), F(5.0f));
            g_supir[i] = native("CREATE_PED_INSIDE_VEHICLE", A(g_mobil[i]), A(4), A(ms), A(-1), A(0), A(0));
            if (g_supir[i]) native("TASK_VEHICLE_DRIVE_WANDER", A(g_supir[i]), A(g_mobil[i]), F(22.0f), A(786603));
        }
        native("SET_MODEL_AS_NO_LONGER_NEEDED", A(mv));
        native("SET_MODEL_AS_NO_LONGER_NEEDED", A(ms));
        return;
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

static int g_tanda[5] = {0};

static void pasangTanda() {
    static const float T[5][3] = { { -1201.0f, -1568.0f, 4.6f }, { 137.0f, -1708.0f, 29.3f },  // gym, barber
        { -48.0f, -1757.0f, 29.4f }, { 265.0f, -1261.0f, 29.3f }, { -724.0f, -935.0f, 19.2f } };  // pom bensin
    static const int IKON[5] = { 311, 71, 361, 361, 361 };  // barbel, gunting, bensin
    for (int i = 0; i < 5; i++) {
        if (g_tanda[i] && (native("DOES_BLIP_EXIST", A(g_tanda[i])) & 0xff)) continue;
        g_tanda[i] = native("ADD_BLIP_FOR_COORD", F(T[i][0]), F(T[i][1]), F(T[i][2]));
        if (!g_tanda[i]) continue;
        native("SET_BLIP_SPRITE", A(g_tanda[i]), A(IKON[i]));
        native("SET_BLIP_AS_SHORT_RANGE", A(g_tanda[i]), A(0));
    }
}

static bool g_ojek = false, g_diantar = false;
static int g_tamu = 0, g_blip = 0, g_tujuan = 0, g_duit = 0;

static void hapusBlip() {
    if (g_blip) native("SET_BLIP_ROUTE", A(g_blip), A(0));
    if (g_blip) native("REMOVE_BLIP", (uint64_t)(uintptr_t)&g_blip);
    g_blip = 0;
}

static void selesaiOjek() { hapusBlip(); lepas(g_tamu); g_diantar = false; }

// Pakai jaket + helm ojek (file skin harus sudah terpasang di game), lepas lagi pas selesai
static void seragam(int me, bool pakai) {
    static const char* CHAR[3] = { "player_zero", "player_one", "player_two" };  // Michael, Franklin, Trevor
    static const int JAKET[3] = { 18, 9, 12 };
    static const int HELM[3]  = { 11, 9, 6 };
    static int dipakai = 0, lama = 0, warna = 0;  // dipakai = ped yang lagi pakai seragam
    if (!pakai) {
        if (dipakai == me) {
            native("SET_PED_COMPONENT_VARIATION", A(me), A(3), A(lama), A(warna), A(0));
            native("CLEAR_PED_PROP", A(me), A(0));
        }
        dipakai = 0;
        return;
    }
    if (dipakai == me) return;
    int model = native("GET_ENTITY_MODEL", A(me));
    for (int i = 0; i < 3; i++) {
        if (model != native("GET_HASH_KEY", S(CHAR[i]))) continue;
        lama = native("GET_PED_DRAWABLE_VARIATION", A(me), A(3));
        warna = native("GET_PED_TEXTURE_VARIATION", A(me), A(3));
        native("SET_PED_COMPONENT_VARIATION", A(me), A(3), A(JAKET[i]), A(0), A(0));
        native("SET_PED_PROP_INDEX", A(me), A(0), A(HELM[i]), A(0), A(1));
        dipakai = me;
    }
}

// Di atas motor, pencet ganti karakter (19) 3x = mulai / berhenti ngojek
static void ojek(int me, int now) {
    static const float TUJUAN[4][3] = { { 26, -1347, 29.5f }, { -1388, -586, 30.2f }, { -97, -1014, 27.3f }, { 137, -1708, 29.3f } };
    static int hitung = 0, terakhir = 0;
    if ((native("IS_CONTROL_JUST_PRESSED", A(0), A(19)) & 0xff) || (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(19)) & 0xff)) {
        hitung = (now - terakhir < 1500) ? hitung + 1 : 1;
        terakhir = now;
        if (hitung >= 3) {
            hitung = 0;
            if (g_ojek || (native("IS_PED_ON_ANY_BIKE", A(me)) & 0xff)) {
                g_ojek = !g_ojek;
                if (!g_ojek) selesaiOjek();
                seragam(me, g_ojek);
            }
        }
    }
    if (!g_ojek) return;

    char info[64];
    snprintf(info, sizeof(info), "OJEK ON  $%d", g_duit);
    teks(info, 0.86f, 0.20f, 80, 200, 255);

    float aku[3], p[3];
    if (!posisi(me, 0, 0, aku)) return;
    if (g_tamu && ((native("IS_ENTITY_DEAD", A(g_tamu), A(0)) & 0xff) || !(native("DOES_ENTITY_EXIST", A(g_tamu)) & 0xff))) selesaiOjek();

    if (!g_tamu) {  // cari penumpang di trotoar depan
        uint64_t aman[3] = {0};
        if (!posisi(me, 40.0f, 5.0f, p)) return;
        if (!(native("GET_SAFE_COORD_FOR_PED", F(p[0]), F(p[1]), F(p[2]), A(1), (uint64_t)(uintptr_t)aman, A(16)) & 0xff)) return;
        for (int k = 0; k < 3; k++) memcpy(&p[k], &aman[k], 4);
        int model = muat("a_m_y_business_01");
        if (!model) return;
        g_tamu = native("CREATE_PED", A(4), A(model), F(p[0]), F(p[1]), F(p[2]), F(0.0f), A(0), A(0));
        native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
        if (!g_tamu) return;
        native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_tamu), A(1));
        g_blip = native("ADD_BLIP_FOR_ENTITY", A(g_tamu));
        return;
    }

    int motor = (native("IS_PED_ON_ANY_BIKE", A(me)) & 0xff) ? native("GET_VEHICLE_PED_IS_IN", A(me), A(0)) : 0;
    if (!g_diantar) {
        if (!motor || !posisi(g_tamu, 0, 0, p) || jarak2(aku, p[0], p[1]) > 6.0f * 6.0f) return;
        static int suruh = 0;
        if (now - suruh > 5000) { suruh = now; native("TASK_ENTER_VEHICLE", A(g_tamu), A(motor), A(10000), A(0), F(1.0f), A(1), A(0)); }
        if (native("IS_PED_IN_VEHICLE", A(g_tamu), A(motor), A(0)) & 0xff) {
            g_diantar = true;
            g_tujuan = (now / 1000) % 4;
            hapusBlip();
            g_blip = native("ADD_BLIP_FOR_COORD", F(TUJUAN[g_tujuan][0]), F(TUJUAN[g_tujuan][1]), F(TUJUAN[g_tujuan][2]));
            native("SET_BLIP_ROUTE", A(g_blip), A(1));
        }
    } else if (motor && jarak2(aku, TUJUAN[g_tujuan][0], TUJUAN[g_tujuan][1]) < 20.0f * 20.0f) {
        native("TASK_LEAVE_VEHICLE", A(g_tamu), A(motor), A(0));
        g_duit += 50;
        selesaiOjek();
    }
}

static int g_gerobak = 0;

static void warung(int me) {
    static const float W[3] = { 34.0f, -1352.0f, 29.3f };
    float aku[3];
    if (!posisi(me, 0, 0, aku) || jarak2(aku, W[0], W[1]) > 100.0f * 100.0f) return;
    if (g_gerobak && (native("DOES_ENTITY_EXIST", A(g_gerobak)) & 0xff)) return;
    int model = muat("prop_hotdogstand_01");
    if (!model) return;
    g_gerobak = native("CREATE_OBJECT", A(model), F(W[0]), F(W[1]), F(W[2]), A(0), A(0), A(0));
    if (g_gerobak) native("PLACE_OBJECT_ON_GROUND_PROPERLY", A(g_gerobak));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
}

static void gym(int me, int now) {
    static int mulai = 0, ke = 0;
    static bool sudah = false;
    float aku[3];
    if (!(native("IS_CONTROL_PRESSED", A(0), A(25)) & 0xff)) { mulai = 0; sudah = false; return; }
    if (!mulai) mulai = now;
    if (sudah || now - mulai < 2000 || !posisi(me, 0, 0, aku) || jarak2(aku, -1201.0f, -1568.0f) > 15.0f * 15.0f) return;
    sudah = true;
    static const char* LATIHAN[] = { "WORLD_HUMAN_MUSCLE_FREE_WEIGHTS", "WORLD_HUMAN_PUSH_UPS", "WORLD_HUMAN_SIT_UPS" };
    native("CLEAR_PED_TASKS", A(me));
    if (ke < 3) native("TASK_START_SCENARIO_IN_PLACE", A(me), S(LATIHAN[ke]), A(0), A(1));
    ke = (ke + 1) % 4;  // keempat kalinya = berhenti
}

static int g_rumah = 0;

// Jalan kaki, tangan kosong, tahan bidik (25) 2 detik di luar gym = bangun / bongkar rumah
static void rumah(int me, int now) {
    static int mulai = 0;
    static bool sudah = false;
    if (!(native("IS_CONTROL_PRESSED", A(0), A(25)) & 0xff)) { mulai = 0; sudah = false; return; }
    if (!mulai) mulai = now;
    if (sudah || now - mulai < 2000 || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) return;
    float aku[3];
    if ((native("IS_PED_ARMED", A(me), A(7)) & 0xff) || !posisi(me, 0, 0, aku)) return;
    if (jarak2(aku, -1201.0f, -1568.0f) <= 15.0f * 15.0f) return;  // di gym: buat latihan
    int model = muat("prop_portacabin01");
    if (!g_rumah && !model) return;  // tunggu model ke-load
    sudah = true;
    if (g_rumah) { native("DELETE_OBJECT", (uint64_t)(uintptr_t)&g_rumah); g_rumah = 0; return; }
    float p[3];
    if (!posisi(me, 8.0f, 0.0f, p)) return;
    g_rumah = native("CREATE_OBJECT", A(model), F(p[0]), F(p[1]), F(p[2]), A(0), A(0), A(0));
    if (g_rumah) {
        native("PLACE_OBJECT_ON_GROUND_PROPERLY", A(g_rumah));
        native("FREEZE_ENTITY_POSITION", A(g_rumah), A(1));
    }
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
}

// Bensin kendaraan yang lagi dipakai; isi otomatis kalau berhenti di pom
static void bensin(int me, int now) {
    static const float POM[3][2] = { { -48, -1757 }, { 265, -1261 }, { -724, -935 } };
    static int mobil = 0, lalu = 0;
    static float isi = 100.0f;
    int dt = lalu ? now - lalu : 0;
    lalu = now;
    if (!(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) return;
    int v = native("GET_VEHICLE_PED_IS_IN", A(me), A(0));
    if (v != mobil) { mobil = v; isi = 60.0f; }  // kendaraan baru: 60%
    int mentah = native("GET_ENTITY_SPEED", A(v));
    float laju; memcpy(&laju, &mentah, 4);
    float aku[3];
    if (!posisi(me, 0, 0, aku)) return;
    bool dipom = false;
    for (int i = 0; i < 3; i++) if (jarak2(aku, POM[i][0], POM[i][1]) < 15.0f * 15.0f) dipom = true;
    if (dt > 0 && dt < 1000) {
        if (dipom && laju < 1.0f) isi += dt * 0.01f;        // penuh sekitar 10 detik
        else if (laju > 1.0f) isi -= dt * 0.0002f;          // habis sekitar 8 menit jalan
    }
    if (isi > 100.0f) isi = 100.0f;
    if (isi <= 0.0f) {
        isi = 0.0f;
        native("SET_VEHICLE_ENGINE_ON", A(v), A(0), A(1), A(1));
    } else if (dipom && laju < 1.0f) native("SET_VEHICLE_ENGINE_ON", A(v), A(1), A(1), A(0));
    char info[32];
    snprintf(info, sizeof(info), "BENSIN %d%%", (int)isi);
    teks(info, 0.86f, 0.24f, 255, 210, 60);
}

// ===== Grafik, jam, cuaca, kepadatan =====
// Ubah angka di sini kalau mau
static const float WARNA = 0.85f;  // 0 = warna asli, 1 = efek penuh
static const float ENTENG = 1.0f;  // SD 685: 0.6 - 0.8, SD 855: 1.0
static const int MS_PER_MENIT = 60000;  // bawaan game 2000, makin gede makin lambat
static int g_lalu = 0, g_tabung = 0;
static const bool SENJA = false;  // true = selalu sore + jalan basah
static int g_jam = -1;
static bool g_pasang = false;

static void realistis_reset() {
    g_jam = -1;
    g_pasang = false;
}

static void realistis_tick() {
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
    native("OVERRIDE_LODSCALE_THIS_FRAME", F(1.15f));  // objek jauh sedikit lebih detail
    native("SET_WANTED_LEVEL_MULTIPLIER", F(0.5f));  // polisi lebih santai
    int jam = native("GET_CLOCK_HOURS");
    if (SENJA) {
        if (jam != 18) native("SET_CLOCK_TIME", A(18), A(30), A(0));
        if (g_jam < 0) native("SET_WEATHER_TYPE_NOW_PERSIST", S("CLEARING"));
        g_jam = jam = 18;
    }

    // Kepadatan kota ngikutin jam
    float padat = 1.5f;
    if ((jam >= 7 && jam <= 9) || (jam >= 16 && jam <= 19)) padat = 2.0f;  // jam sibuk
    else if (jam >= 23 || jam <= 4) padat = 0.8f;                          // tengah malam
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

static void realistis_unload() {
    if (g_call) {
        native("CLEAR_TIMECYCLE_MODIFIER");
        native("CLEAR_WEATHER_TYPE_PERSIST");
        native("PAUSE_CLOCK", A(0));
        native("SET_WANTED_LEVEL_MULTIPLIER", F(1.0f));
    }
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    realistis_reset();
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    int now = native("GET_GAME_TIMER");
    static int cek = 0;
    if (now - cek > 1000) { cek = now; isiWarga(me); isiMobil(me, now); pasangTanda(); warung(me); }

    // Jongkok (36) 2x cepat = pakai / lepas samaran
    if (native("IS_CONTROL_JUST_PRESSED", A(0), A(36)) & 0xff) {
        if (g_ketuk && now - g_ketuk < 600) {
            g_ketuk = 0;
            float aku[3] = {0};
            posisi(me, 0, 0, aku);
            if (jarak2(aku, 137.0f, -1708.0f) < 15.0f * 15.0f) {  // barber: ganti rambut
                int jumlah = native("GET_NUMBER_OF_PED_DRAWABLE_VARIATIONS", A(me), A(2));
                if (jumlah > 0) {
                    int baru = (native("GET_PED_DRAWABLE_VARIATION", A(me), A(2)) + 1) % jumlah;
                    native("SET_PED_COMPONENT_VARIATION", A(me), A(2), A(baru), A(0), A(0));
                }
            } else {
                g_samaran = !g_samaran;
                if (g_samaran) native("SET_PED_RANDOM_COMPONENT_VARIATION", A(me), A(0));
                else native("SET_PED_DEFAULT_COMPONENT_VARIATION", A(me));
            }
        } else g_ketuk = now;
    }

    realistis_tick();
    ojek(me, now);
    gym(me, now);
    rumah(me, now);
    bensin(me, now);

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
    if (g_call) {
        if (g_rumah) { native("DELETE_OBJECT", (uint64_t)(uintptr_t)&g_rumah); g_rumah = 0; }
        if (g_gerobak) { native("DELETE_OBJECT", (uint64_t)(uintptr_t)&g_gerobak); g_gerobak = 0; }
        seragam(native("PLAYER_PED_ID"), false);
        selesaiOjek();
        g_ojek = false;
        for (int i = 0; i < 5; i++) if (g_tanda[i]) { native("REMOVE_BLIP", (uint64_t)(uintptr_t)&g_tanda[i]); g_tanda[i] = 0; }
        for (int t = 0; t < JML; t++) for (int i = 0; i < 10; i++) lepas(g_ped[t][i]);
        for (int i = 0; i < ADA_MOBIL; i++) { lepas(g_supir[i]); lepas(g_mobil[i]); }
    }
    realistis_unload();
    g_call = nullptr;
}
