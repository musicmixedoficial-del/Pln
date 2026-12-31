// Spider-Man: ayun jaring, tarik diri, lari di tembok, jurus jaring
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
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

static const char* TINJU = "melee@unarmed@streamed_core";
static float analog(int c) {
    const uint64_t in[] = { A(0), A(c) };
    uint64_t out[8] = {0};
    if (!g_call("GET_DISABLED_CONTROL_NORMAL", in, 2, out)) return 0;
    float v;
    memcpy(&v, &out[0], 4);
    return v;
}

static void suara(const char* nama, const char* set) {
    native("PLAY_SOUND_FRONTEND", A(-1), S(nama), S(set), A(1));
}

static bool vektor(const char* nama, const uint64_t* in, int n, float* v) {
    uint64_t out[8] = {0};
    if (!g_call(nama, in, n, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&v[i], &out[i], 4);
    return true;
}

// Titik yang kena di garis a -> b. false = gak kena apa-apa
static bool kena(int me, const float* a, const float* b, float* titik) {
    int h = native("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", F(a[0]), F(a[1]), F(a[2]), F(b[0]), F(b[1]), F(b[2]), A(-1), A(me), A(7));
    uint64_t hit = 0, ent = 0, ujung[3] = {0}, normal[3] = {0};
    int status = native("GET_SHAPE_TEST_RESULT", A(h), (uint64_t)(uintptr_t)&hit, (uint64_t)(uintptr_t)ujung,
                        (uint64_t)(uintptr_t)normal, (uint64_t)(uintptr_t)&ent);
    if (status != 2 || !(hit & 0xff)) return false;
    for (int i = 0; i < 3; i++) memcpy(&titik[i], &ujung[i], 4);
    return true;
}

static bool posisi(int ent, float* p) {
    const uint64_t in[] = { A(ent), A(1) };
    return vektor("GET_ENTITY_COORDS", in, 2, p);
}

// Orang hidup & masih berdiri yang paling deket
static int cariOrang(int me, float radius, int kecuali) {
    uint64_t daftar[34] = {16};  // [0] = kapasitas, sisanya id ped
    int n = native("GET_PED_NEARBY_PEDS", A(me), (uint64_t)(uintptr_t)daftar, A(-1));
    float a[3], b[3], terdekat = radius;
    int hasil = 0;
    if (!posisi(me, a)) return 0;
    for (int i = 0; i < n && i < 16; i++) {
        int ped = (int)daftar[i + 1];
        if (!ped || ped == me || ped == kecuali) continue;
        if (native("IS_PED_DEAD_OR_DYING", A(ped), A(1)) & 0xff) continue;
        if (native("IS_PED_RAGDOLL", A(ped)) & 0xff) continue;
        if (native("IS_PED_IN_ANY_VEHICLE", A(ped), A(0)) & 0xff) continue;
        if (!posisi(ped, b)) continue;
        float j = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
        if (j < terdekat) { terdekat = j; hasil = ped; }
    }
    return hasil;
}

static int cariMobil(int me, const float* a) {
    uint64_t daftar[34] = {16};
    int n = native("GET_PED_NEARBY_VEHICLES", A(me), (uint64_t)(uintptr_t)daftar);
    float b[3], terdekat = 7.0f;  // titik tengah mobil gede bisa jauh
    int hasil = 0;
    for (int i = 0; i < n && i < 16; i++) {
        int m = (int)daftar[i + 1];
        if (!m || !posisi(m, b)) continue;
        float j = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
        if (j < terdekat) { terdekat = j; hasil = m; }
    }
    if (!hasil) hasil = native("GET_CLOSEST_VEHICLE", F(a[0]), F(a[1]), F(a[2]), F(7.0f), A(0), A(127));
    return hasil;
}

static void tulis(const char* t, float x, float y, float skala) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(skala), F(skala));
    native("SET_TEXT_COLOUR", A(210), A(235), A(255), A(230));
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(t));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

static float angka(const char* nama, int ent) {
    const uint64_t in[] = { A(ent) };
    uint64_t out[8] = {0};
    float v = 0;
    if (g_call(nama, in, 1, out)) memcpy(&v, &out[0], 4);
    return v;
}


static const int T_UBAH = 27, T_GANTI = 25, T_PAKAI = 24, T_LOMPAT = 22;
enum { TARIK, TENDANG, IKAT, LISTRIK, BOM, REBUT, HANTAM_J, GELOMBANG, DRONE, RANJAU, MATRIKS, UMPAN, BLOSSOM, RODEO, JUMLAH };
static const char* NAMA[JUMLAH] = { "TARIK DIRI", "TENDANG JARING", "IKAT JARING", "JARING LISTRIK", "BOM JARING", "REBUT SENJATA",
    "JARING HANTAM", "GELOMBANG KEJUT", "DRONE LABA-LABA", "RANJAU JARING", "MATRIKS GANTUNG", "UMPAN HOLO", "PUSARAN JARING", "WEB RODEO" };

enum { BEBAS, AYUN, ZIP, TEMBOK };
static int g_mode = BEBAS, g_jurus = 0, g_tahanUbah = 0, g_tahanLompat = 0, g_lalu = 0;
static bool g_spidey = false, g_kunci = false;
static float g_jangkar[3], g_v[3], g_tali = 30.0f;
struct Ikat { int ped, sampai; };
static Ikat g_ikat[8];

static const char* D_AYUN = "skydive@base";
static const char* D_LARI = "move_m@brave";
static const char* D_DARAT = "amb@medic@standing@kneel@base";
static const char* TINJU_D = TINJU;

static float panjang(const float* a) { return sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]); }

static void anim(int me, const char* d, const char* k, int flag, int lama = -1) {
    if ((native("HAS_ANIM_DICT_LOADED", S(d)) & 0xff) && !(native("IS_ENTITY_PLAYING_ANIM", A(me), S(d), S(k), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(d), S(k), F(6.0f), F(-4.0f), A(lama), A(flag), F(0.0f), A(0), A(0), A(0));
}

static int g_tangan = 57005, g_salto = 0;
static float g_jatuh = 0;  // kecepatan jatuh paling kenceng

// garis jaring dari tangan ke titik
static void jaring(int me, const float* ke) {
    float a[3];
    const uint64_t in[] = { A(me), A(g_tangan), F(0.0f), F(0.0f), F(0.0f) };
    if (!vektor("GET_PED_BONE_COORDS", in, 5, a)) return;
    native("DRAW_LINE", F(a[0]), F(a[1]), F(a[2]), F(ke[0]), F(ke[1]), F(ke[2]), A(245), A(245), A(245), A(255));
    native("DRAW_LINE", F(a[0] + 0.02f), F(a[1]), F(a[2]), F(ke[0] + 0.02f), F(ke[1]), F(ke[2]), A(245), A(245), A(245), A(255));
    native("DRAW_LINE", F(a[0]), F(a[1]), F(a[2] + 0.02f), F(ke[0]), F(ke[1]), F(ke[2] + 0.02f), A(245), A(245), A(245), A(255));
}

static bool arahKamera(float* cam, float* arah) {
    float rot[3];
    const uint64_t urut[] = { A(2) };
    if (!vektor("GET_GAMEPLAY_CAM_COORD", urut, 0, cam) || !vektor("GET_GAMEPLAY_CAM_ROT", urut, 1, rot)) return false;
    float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
    arah[0] = -sinf(y) * cosf(p); arah[1] = cosf(y) * cosf(p); arah[2] = sinf(p);
    return true;
}

static void lepas(int me) {
    g_mode = BEBAS;
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(1));
    float rot_z = angka("GET_ENTITY_HEADING", me);
    native("SET_ENTITY_ROTATION", A(me), F(0.0f), F(0.0f), F(rot_z), A(2), A(1));
    native("CLEAR_PED_TASKS", A(me));
}

static void mulaiAyun(int me) {
    float pos[3], cam[3], arah[3], titik[3];
    if (!posisi(me, pos) || !arahKamera(cam, arah)) return;
    float datar = sqrtf(arah[0]*arah[0] + arah[1]*arah[1]);
    if (datar < 0.1f) return;
    g_jangkar[0] = pos[0] + arah[0] / datar * 22.0f;
    g_jangkar[1] = pos[1] + arah[1] / datar * 22.0f;
    g_jangkar[2] = pos[2] + 28.0f;
    if (kena(me, pos, g_jangkar, titik)) memcpy(g_jangkar, titik, sizeof(titik));  // nempel ke gedung
    float r[3] = { pos[0]-g_jangkar[0], pos[1]-g_jangkar[1], pos[2]-g_jangkar[2] };
    g_tali = panjang(r);
    const uint64_t in[] = { A(me) };
    if (!vektor("GET_ENTITY_VELOCITY", in, 1, g_v)) return;
    g_v[0] += arah[0] / datar * 10.0f; g_v[1] += arah[1] / datar * 10.0f;
    g_mode = AYUN;
    g_salto = 0;
    g_tangan = g_tangan == 57005 ? 18905 : 57005;  // ganti tangan tiap ayunan
    if (panjang(g_v) > 20.0f) native("ANIMPOSTFX_PLAY", S("RaceTurbo"), A(400), A(0));
    suara("Hit", "RESPAWN_ONLINE_SOUNDSET");
}

// ayunan bandul: gravitasi + tali gak boleh memanjang
static void ayun(int me, float dt) {
    float pos[3], cam[3], arah[3];
    if (!posisi(me, pos) || !arahKamera(cam, arah)) return;
    g_v[2] -= 22.0f * dt;
    float dorong = -analog(31);
    g_v[0] += arah[0] * dorong * 14.0f * dt;
    g_v[1] += arah[1] * dorong * 14.0f * dt;
    float r[3] = { pos[0]-g_jangkar[0], pos[1]-g_jangkar[1], pos[2]-g_jangkar[2] };
    float j = panjang(r);
    if (j > 1.0f && j >= g_tali - 0.5f) {
        for (int i = 0; i < 3; i++) r[i] /= j;
        float keluar = g_v[0]*r[0] + g_v[1]*r[1] + g_v[2]*r[2];
        for (int i = 0; i < 3; i++) {
            if (keluar > 0) g_v[i] -= r[i] * keluar;
            g_v[i] -= r[i] * (j - g_tali) * 4.0f * dt;
        }
    }
    float laju = panjang(g_v);
    if (laju > 45.0f) for (int i = 0; i < 3; i++) g_v[i] *= 45.0f / laju;
    if (angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", me) < 2.0f && g_v[2] < 0) g_v[2] = 4.0f;  // jangan nyeret tanah
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    native("SET_ENTITY_VELOCITY", A(me), F(g_v[0]), F(g_v[1]), F(g_v[2]));
    // badan ikut arah ayunan: nukik pas turun, ndongak pas naik, miring pas belok
    float datar = sqrtf(g_v[0]*g_v[0] + g_v[1]*g_v[1]);
    native("SET_ENTITY_ROTATION", A(me), F(atan2f(g_v[2], datar) / 0.0174533f * 0.6f), F(analog(30) * 25.0f),
           F(atan2f(-g_v[0], g_v[1]) / 0.0174533f), A(2), A(1));
    anim(me, D_AYUN, "free_idle", 1);
    jaring(me, g_jangkar);
}

static void zip(int me) {
    float pos[3];
    if (!posisi(me, pos)) return;
    float d[3] = { g_jangkar[0]-pos[0], g_jangkar[1]-pos[1], g_jangkar[2]-pos[2] };
    float j = panjang(d);
    if (j < 3.0f) {  // nyampe: lontar sambil salto
        lepas(me);
        native("SET_ENTITY_VELOCITY", A(me), F(d[0] * 4.0f), F(d[1] * 4.0f), F(14.0f));
        g_salto = native("GET_GAME_TIMER");
        return;
    }
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    native("SET_ENTITY_VELOCITY", A(me), F(d[0]/j*40.0f), F(d[1]/j*40.0f), F(d[2]/j*40.0f));
    anim(me, D_AYUN, "free_idle", 1);
    jaring(me, g_jangkar);
}

// lari di tembok: dorong analog ke depan sambil nempel
static bool adaTembok(int me) {
    float pos[3], titik[3], f[3];
    const uint64_t in[] = { A(me) };
    if (!posisi(me, pos) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f)) return false;
    float h = angka("GET_ENTITY_HEADING", me) * 0.0174533f;
    const float depan[3] = { pos[0] - sinf(h) * 1.4f, pos[1] + cosf(h) * 1.4f, pos[2] };
    return kena(me, pos, depan, titik);
}

static void tembok(int me) {
    if (!adaTembok(me)) {  // sampe atap: loncat ke atas
        float h = angka("GET_ENTITY_HEADING", me) * 0.0174533f;
        lepas(me);
        native("SET_ENTITY_VELOCITY", A(me), F(-sinf(h) * 7.0f), F(cosf(h) * 7.0f), F(8.0f));
        return;
    }
    float h = angka("GET_ENTITY_HEADING", me);
    float maju = -analog(31), r = h * 0.0174533f;
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    native("SET_ENTITY_VELOCITY", A(me), F(-sinf(r) * 0.8f), F(cosf(r) * 0.8f), F(maju * 11.0f));
    anim(me, D_LARI, "run", 1);
    native("SET_ENTITY_ROTATION", A(me), F(90.0f), F(0.0f), F(h), A(2), A(1));
}

static void ikat(int ped, int now, int lama) {
    for (Ikat& k : g_ikat) if (!k.ped) {
        k.ped = ped; k.sampai = now + lama;
        native("SET_PED_TO_RAGDOLL", A(ped), A(lama), A(lama), A(0), A(0), A(0), A(0));
        native("FREEZE_ENTITY_POSITION", A(ped), A(1));
        return;
    }
}

static void bebaskan(int now) {
    for (Ikat& k : g_ikat) if (k.ped && now >= k.sampai) {
        if (native("DOES_ENTITY_EXIST", A(k.ped)) & 0xff) native("FREEZE_ENTITY_POSITION", A(k.ped), A(0));
        k.ped = 0;
    }
}

static int g_drone = 0, g_droneJeda = 0, g_ranjauAktif = 0, g_matriks = 0, g_umpan = 0;
static float g_ranjau[3], g_holo[3];
static int g_angkat[8] = {0};

// semua orang hidup di sekitar
static int sekitar(int me, float radius, int* hasil) {
    uint64_t daftar[34] = {16};
    int n = native("GET_PED_NEARBY_PEDS", A(me), (uint64_t)(uintptr_t)daftar, A(-1)), isi = 0;
    float a[3], b[3];
    if (!posisi(me, a)) return 0;
    for (int i = 0; i < n && i < 16 && isi < 8; i++) {
        int ped = (int)daftar[i + 1];
        if (!ped || ped == me || (native("IS_PED_DEAD_OR_DYING", A(ped), A(1)) & 0xff) || !posisi(ped, b)) continue;
        float d[3] = { b[0]-a[0], b[1]-a[1], b[2]-a[2] };
        if (panjang(d) < radius) hasil[isi++] = ped;
    }
    return isi;
}

static void jatuhkan(int ped, float x, float y, float z) {
    native("SET_PED_TO_RAGDOLL", A(ped), A(3000), A(3000), A(0), A(0), A(0), A(0));
    native("SET_ENTITY_VELOCITY", A(ped), F(x), F(y), F(z));
}

// jurus area & alat. true = udah ditangani
static bool alatJaring(int me, int now) {
    float a[3], b[3], cam[3], arah[3];
    int p[8];
    if (g_jurus < GELOMBANG || !posisi(me, a)) return false;
    if (g_jurus == GELOMBANG || g_jurus == BLOSSOM) {
        int n = sekitar(me, 12.0f, p);
        if (g_jurus == BLOSSOM) native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(10.0f));
        for (int i = 0; i < n; i++) {
            if (!posisi(p[i], b)) continue;
            jaring(me, b);
            if (g_jurus == BLOSSOM) ikat(p[i], now, 8000);
            else jatuhkan(p[i], (b[0]-a[0]) * 4.0f, (b[1]-a[1]) * 4.0f, 8.0f);
        }
        native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.3f));
    } else if (g_jurus == DRONE) g_drone = now + 8000;
    else if (g_jurus == MATRIKS) {
        for (int& h : g_angkat) h = 0;
        sekitar(me, 12.0f, g_angkat);
        g_matriks = now + 5000;
    } else if (g_jurus == RANJAU || g_jurus == UMPAN) {
        float jauh[3], titik[3];
        if (!arahKamera(cam, arah)) return true;
        for (int i = 0; i < 3; i++) jauh[i] = cam[i] + arah[i] * 40.0f;
        if (!kena(me, cam, jauh, titik)) return true;
        jaring(me, titik);
        if (g_jurus == RANJAU) { memcpy(g_ranjau, titik, sizeof(titik)); g_ranjauAktif = 1; return true; }
        memcpy(g_holo, titik, sizeof(titik));
        g_umpan = now + 6000;
        int n = sekitar(me, 30.0f, p);
        for (int i = 0; i < n; i++)
            native("TASK_GO_STRAIGHT_TO_COORD", A(p[i]), F(titik[0]), F(titik[1]), F(titik[2]), F(2.0f), A(6000), F(0.0f), F(0.5f));
    } else if (g_jurus == RODEO) {  // tarik mobil terdekat, lempar ke arah kamera
        int m = native("GET_CLOSEST_VEHICLE", F(a[0]), F(a[1]), F(a[2]), F(15.0f), A(0), A(127));
        if (!m || !arahKamera(cam, arah) || !posisi(m, b)) return true;
        jaring(me, b);
        native("SET_ENTITY_VELOCITY", A(m), F(arah[0] * 40.0f), F(arah[1] * 40.0f), F(arah[2] * 40.0f + 9.0f));
    }
    return true;
}

// alat yang masih jalan, dicek tiap frame
static void jalankanAlat(int me, int now) {
    float a[3], b[3];
    int p[8];
    if (!posisi(me, a)) return;
    if (now < g_drone) {
        const float atas[3] = { a[0], a[1], a[2] + 1.4f };
        native("DRAW_LIGHT_WITH_RANGE", F(atas[0]), F(atas[1]), F(atas[2]), A(255), A(60), A(60), F(2.0f), F(8.0f));
        if (now > g_droneJeda) {
            g_droneJeda = now + 900;
            int ped = cariOrang(me, 15.0f, 0);
            if (ped && posisi(ped, b)) {
                native("DRAW_LINE", F(atas[0]), F(atas[1]), F(atas[2]), F(b[0]), F(b[1]), F(b[2]), A(255), A(60), A(60), A(255));
                jatuhkan(ped, 0.0f, 0.0f, 3.0f);
                native("APPLY_DAMAGE_TO_PED", A(ped), A(30), A(1), A(0));
            }
        }
    }
    if (g_ranjauAktif) {
        native("DRAW_LIGHT_WITH_RANGE", F(g_ranjau[0]), F(g_ranjau[1]), F(g_ranjau[2] + 0.2f), A(255), A(255), A(255), F(1.5f), F(6.0f));
        int n = sekitar(me, 40.0f, p);
        for (int i = 0; i < n; i++) {
            if (!posisi(p[i], b)) continue;
            float d[3] = { b[0]-g_ranjau[0], b[1]-g_ranjau[1], b[2]-g_ranjau[2] };
            if (panjang(d) < 3.0f) { ikat(p[i], now, 8000); g_ranjauAktif = 0; }
        }
    }
    if (g_matriks) {
        for (int h : g_angkat) {
            if (!h || !(native("DOES_ENTITY_EXIST", A(h)) & 0xff)) continue;
            if (now < g_matriks) jatuhkan(h, 0.0f, 0.0f, angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", h) < 4.0f ? 3.0f : 0.3f);
        }
        if (now >= g_matriks) g_matriks = 0;
    }
    if (now < g_umpan) native("DRAW_LIGHT_WITH_RANGE", F(g_holo[0]), F(g_holo[1]), F(g_holo[2] + 1.0f), A(60), A(150), A(255), F(3.0f), F(10.0f));
}

static void pakai(int me, int now) {
    anim(me, "anim@mp_snowball", "pickup_snowball", 48, 500);
    if (g_jurus == TARIK) {
        float cam[3], arah[3], jauh[3], titik[3];
        if (!arahKamera(cam, arah)) return;
        for (int i = 0; i < 3; i++) jauh[i] = cam[i] + arah[i] * 90.0f;
        if (kena(me, cam, jauh, titik)) { memcpy(g_jangkar, titik, sizeof(titik)); g_mode = ZIP; suara("Hit", "RESPAWN_ONLINE_SOUNDSET"); }
        return;
    }
    if (alatJaring(me, now)) return;
    int ped = cariOrang(me, 15.0f, 0);
    float a[3], b[3];
    if (!ped || !posisi(me, a) || !posisi(ped, b)) return;
    float d[3] = { b[0]-a[0], b[1]-a[1], b[2]-a[2] };
    float j = panjang(d);
    if (j < 0.1f) return;
    native("SET_ENTITY_HEADING", A(me), F(atan2f(-d[0], d[1]) / 0.0174533f));
    jaring(me, b);
    if (g_jurus == TENDANG) {
        native("SET_ENTITY_VELOCITY", A(me), F(d[0]/j*25.0f), F(d[1]/j*25.0f), F(5.0f));
        anim(me, TINJU_D, "heavy_punch_a", 0, 700);
        native("SET_PED_TO_RAGDOLL", A(ped), A(3000), A(3000), A(0), A(0), A(0), A(0));
        native("SET_ENTITY_VELOCITY", A(ped), F(d[0]/j*20.0f), F(d[1]/j*20.0f), F(10.0f));
        native("APPLY_DAMAGE_TO_PED", A(ped), A(60), A(1), A(0));
    } else if (g_jurus == IKAT) ikat(ped, now, 8000);
    else if (g_jurus == LISTRIK) {
        ikat(ped, now, 4000);
        native("SET_PED_TO_RAGDOLL", A(ped), A(4000), A(4000), A(2), A(0), A(0), A(0));
        native("APPLY_DAMAGE_TO_PED", A(ped), A(40), A(1), A(0));
        native("DRAW_LIGHT_WITH_RANGE", F(b[0]), F(b[1]), F(b[2]), A(80), A(180), A(255), F(5.0f), F(12.0f));
    } else if (g_jurus == BOM) {
        for (int i = 0, lewat = 0; i < 6 && ped; i++) {
            ikat(ped, now, 8000);
            lewat = ped;
            ped = cariOrang(me, 15.0f, lewat);  // yang udah keiket ragdoll, jadi kelewat
        }
    } else if (g_jurus == HANTAM_J) {
        jatuhkan(ped, d[0]/j*35.0f, d[1]/j*35.0f, 6.0f);
        native("APPLY_DAMAGE_TO_PED", A(ped), A(50), A(1), A(0));
    } else if (g_jurus == REBUT) native("REMOVE_ALL_PED_WEAPONS", A(ped), A(1));
}

// tahan HP 3 detik = jadi Spider-Man / balik
static void gantiKostum(int now) {
    bool pencet = native("IS_DISABLED_CONTROL_PRESSED", A(0), A(T_UBAH)) & 0xff;
    if (!pencet) { g_tahanUbah = 0; g_kunci = false; return; }
    if (g_kunci) return;
    if (!g_tahanUbah) g_tahanUbah = now;
    if (now - g_tahanUbah > 300) tulis("SPIDER-MAN...", 0.45f, 0.92f, 0.5f);
    if (now - g_tahanUbah < 3000) return;
    g_kunci = true;
    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    if (!g_spidey) g_spidey = true;
    else {
        lepas(me);
        g_spidey = false;
        native("SET_PLAYER_INVINCIBLE", A(pl), A(0));
        native("SET_PED_CAN_RAGDOLL", A(me), A(1));
        native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(pl), F(1.0f));
    }
    suara("FocusIn", "HintCamSounds");
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_mode = BEBAS; g_spidey = g_kunci = false; g_jurus = g_tahanUbah = g_tahanLompat = 0;
    for (Ikat& k : g_ikat) k.ped = 0;
    g_drone = g_ranjauAktif = g_matriks = g_umpan = g_salto = 0;
    g_jatuh = 0;
    g_tangan = 57005;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    float dt = (now - g_lalu) / 1000.0f;
    if (dt > 0.05f) dt = 0.05f;
    g_lalu = now;
    native("DISABLE_CONTROL_ACTION", A(0), A(T_UBAH), A(1));
    gantiKostum(now);
    bebaskan(now);
    if (!g_spidey) return;

    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    for (const char* d : { D_AYUN, D_LARI, D_DARAT, TINJU_D, "anim@mp_snowball" }) native("REQUEST_ANIM_DICT", S(d));
    native("SET_PLAYER_INVINCIBLE", A(pl), A(1));
    native("SET_PED_CAN_RAGDOLL", A(me), A(0));
    native("REMOVE_WEAPON_FROM_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))));
    if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) { if (g_mode != BEBAS) lepas(me); return; }
    native("SET_SUPER_JUMP_THIS_FRAME", A(pl));
    native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(pl), F(1.45f));
    for (int c : {24, 25, 140, 141, 142, 257}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));

    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(T_GANTI)) & 0xff) {
        g_jurus = (g_jurus + 1) % JUMLAH;
        suara("SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET");
    }
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(T_PAKAI)) & 0xff) pakai(me, now);
    jalankanAlat(me, now);
    tulis(NAMA[g_jurus], 0.45f, 0.92f, 0.5f);

    // tahan lompat di udara = ayun, lepas = meluncur
    bool lompat = native("IS_CONTROL_PRESSED", A(0), A(T_LOMPAT)) & 0xff;
    if (!lompat) g_tahanLompat = 0; else if (!g_tahanLompat) g_tahanLompat = now;
    bool udara = native("IS_ENTITY_IN_AIR", A(me)) & 0xff;
    if (g_mode == AYUN && !lompat) {
        lepas(me);
        native("SET_ENTITY_VELOCITY", A(me), F(g_v[0] * 1.1f), F(g_v[1] * 1.1f), F(g_v[2] + 6.0f));
        g_salto = now;
    } else if (g_mode == BEBAS && udara && g_tahanLompat && now - g_tahanLompat > 250) mulaiAyun(me);
    else if (g_mode == BEBAS && -analog(31) > 0.7f && (native("IS_CONTROL_PRESSED", A(0), A(21)) & 0xff) && adaTembok(me)) g_mode = TEMBOK;

    // salto, nukik, sama pendaratan superhero
    float vel[3] = {0, 0, 0};
    const uint64_t siapa[] = { A(me) };
    vektor("GET_ENTITY_VELOCITY", siapa, 1, vel);
    const float hadap = angka("GET_ENTITY_HEADING", me), tinggi = angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", me);
    if (g_mode == BEBAS && udara) {
        if (vel[2] < g_jatuh) g_jatuh = vel[2];
        const bool nukik = (native("IS_CONTROL_PRESSED", A(0), A(21)) & 0xff) && tinggi > 6.0f;
        if (g_salto && now - g_salto < 600) {
            anim(me, D_AYUN, "free_idle", 1);
            native("SET_ENTITY_ROTATION", A(me), F(-(now - g_salto) * 0.6f), F(0.0f), F(hadap), A(2), A(1));
        } else if (nukik) {
            anim(me, D_AYUN, "free_idle", 1);
            native("SET_ENTITY_VELOCITY", A(me), F(vel[0]), F(vel[1]), F(-40.0f));
            native("SET_ENTITY_ROTATION", A(me), F(-75.0f), F(0.0f), F(hadap), A(2), A(1));
        } else if (g_salto) {
            g_salto = 0;
            native("SET_ENTITY_ROTATION", A(me), F(0.0f), F(0.0f), F(hadap), A(2), A(1));
        }
    } else if (g_mode == BEBAS) {
        if (g_jatuh < -14.0f) {
            native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
            native("SET_ENTITY_ROTATION", A(me), F(0.0f), F(0.0f), F(hadap), A(2), A(1));
            anim(me, D_DARAT, "base", 0, 700);
            native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.25f));
        }
        g_jatuh = 0;
        g_salto = 0;
    } else g_jatuh = 0;

    if (g_mode == AYUN) ayun(me, dt);
    else if (g_mode == ZIP) zip(me);
    else if (g_mode == TEMBOK) { if (-analog(31) < 0.2f) lepas(me); else tembok(me); }
}

EXPORT void luvhub_plugin_unload() {
    if (g_call) {
        int me = native("PLAYER_PED_ID");
        bebaskan(0x7fffffff);
        if (g_spidey) {
            lepas(me);
            native("SET_PLAYER_INVINCIBLE", A(native("PLAYER_ID")), A(0));
            native("SET_PED_CAN_RAGDOLL", A(me), A(1));
        }
    }
    g_call = nullptr;
}
