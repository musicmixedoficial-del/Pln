// Armor terbang: terbang, kebal, pukulan & peluru meledak. Plugin berdiri sendiri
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

static bool g_on = false;
static int g_ketuk = 0;
static int g_api[12] = {0};  // tiga lapis api per titik, gantian
static int g_ekor[4] = {0, 0, 0, 0};  // semburan + jejak di kaki
static bool g_pose = false, g_mendarat = false;
static float g_sisaTurun = 0;  // meter yang masih harus diturunin
static int g_sampai = 0;
static bool g_turun = false;  // klik lari = turun, klik lagi = rem
static bool g_boost = false;  // lagi ngebut
static int g_slam = 0;  // waktu mulai hantaman (0 = gak)
static bool g_suit = false;  // lagi pake armor (g_on = lagi terbang)

// Lapisan api dari Thruster.cs: semburan velum + jejak asap, di dua kaki
static void ekor(int me) {
    const int kaki[2] = { 14201, 52301 };
    const char* efek[2] = { "veh_exhaust_velum", "proj_tank_trail" };
    for (int i = 2; i < 4; i++) {
        if (g_ekor[i] && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_ekor[i])) & 0xff)) continue;
        native("USE_PARTICLE_FX_ASSET", S("core"));
        g_ekor[i] = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S(efek[i / 2]), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(90.0f), F(0.0f),
                           A(native("GET_PED_BONE_INDEX", A(me), A(kaki[i % 2]))), F(0.25f), A(0), A(0), A(0));
    }
}

static bool vektor(const char* nama, const uint64_t* in, int n, float* v);

// NOS di dua kaki, looped = gak berhenti sampe armor dimatiin
static void nos(int me) {
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    const int tulang[4] = { 14201, 52301, 18905, 57005 };  // kaki kiri, kanan, tangan kiri, kanan
    for (int k = 0; k < 2; k++) {  // silau putih kekuningan di telapak kaki
        float kk[3];
        const uint64_t in[] = { A(me), A(tulang[k]), F(0.0f), F(0.0f), F(0.0f) };
        if (vektor("GET_PED_BONE_COORDS", in, 5, kk))
            native("DRAW_LIGHT_WITH_RANGE", F(kk[0]), F(kk[1]), F(kk[2] - 0.15f), A(255), A(225), A(140), F(g_boost ? 5.0f : 3.0f), F(g_boost ? 20.0f : 12.0f));
    }
    // api jet nitro (oranye-kuning), efek semburan jadi gak bisa padam kayak api biasa
    native("REQUEST_NAMED_PTFX_ASSET", S("veh_xs_vehicle_mods"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("veh_xs_vehicle_mods")) & 0xff)) return;
    // Efek api bisa abis sendiri. Dua lapis disegerin gantian, jadi selalu ada yang nyala
    static int segar = 0, lapis = 0;
    int skrg = native("GET_GAME_TIMER");
    if (skrg - segar > 400) {
        segar = skrg;
        lapis = (lapis + 1) % 3;
        for (int j = lapis * 4; j < lapis * 4 + 4; j++) { if (g_api[j]) native("STOP_PARTICLE_FX_LOOPED", A(g_api[j]), A(0)); g_api[j] = 0; }
    }
    for (int j = 0; j < 12; j++) {
        const int i = j % 4;
        if (g_api[j] && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_api[j])) & 0xff)) {
            native("SET_PARTICLE_FX_LOOPED_EVOLUTION", A(g_api[j]), S("throttle"), F(1.0f), A(0));
            // api gede pas ngebut
            native("SET_PARTICLE_FX_LOOPED_SCALE", A(g_api[j]), F(i < 2 ? (g_boost ? 0.55f : 0.32f) : (g_boost ? 0.14f : 0.08f)));
            continue;
        }
        native("USE_PARTICLE_FX_ASSET", S("veh_xs_vehicle_mods"));
        g_api[j] = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S("veh_nitrous"), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(90.0f), F(0.0f),
                          A(native("GET_PED_BONE_INDEX", A(me), A(tulang[i]))), F(i < 2 ? (g_boost ? 0.55f : 0.32f) : (g_boost ? 0.14f : 0.08f)), A(0), A(0), A(0));  // ukuran NOS (kaki : tangan)
    }
}

// Pose terbang, nama animasi sama kayak SuitOperator.cs
enum Gaya { DIAM, NAIK, MAJU, NGEBUT, MUNDUR, TURUN };
struct Lapis { const char* dict; const char* klip; };
static const Lapis BADAN[] = {  // seluruh badan (flag 1)
    { "move_m@generic", "idle" },
    { "move_m@generic", "idle" },
    { "move_m@generic", "idle" },
    { "missfam5_yoga", "c5_pose" },
    { "move_m@generic", "idle" },
    { "missfam5_yoga", "c5_pose" },
};
static const Lapis TANGAN[] = {  // badan atas (flag 49)
    { "move_m@wading", "idle_intro" },
    { "move_m@wading", "idle_intro" },
    { "move_m@wading", "idle_intro" },
    { "swimming@scuba", "dive_glide" },
    { "move_m@wading", "idle_intro" },
    { "missfra1mcs_2_crew_react", "handsup_standing_base" },
};
static int g_gaya = -1;
static bool g_nembak = false;  // tangan lagi dipake nembak

static void main_lapis(int me, const Lapis& l, int flag) {
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(l.dict), S(l.klip), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(l.dict), S(l.klip), F(3.0f), F(-3.0f), A(-1), A(flag), F(0.0f), A(0), A(0), A(0));
}

static bool siap(const char* d) {
    native("REQUEST_ANIM_DICT", S(d));
    return native("HAS_ANIM_DICT_LOADED", S(d)) & 0xff;
}
static const Lapis MELAYANG = { "iron_man_melayang", "iron_man_melayang" };
static bool g_layang = false;  // anim melayang lagi jalan

static void pose(int me, int gaya) {
    const bool layang = gaya == DIAM && siap(MELAYANG.dict);  // ycd gak ada = pose lama
    if (g_layang && !layang) native("STOP_ANIM_TASK", A(me), S(MELAYANG.dict), S(MELAYANG.klip), F(3.0f));
    g_layang = layang;
    if (layang) {
        if (g_gaya >= 0) {
            native("STOP_ANIM_TASK", A(me), S(BADAN[g_gaya].dict), S(BADAN[g_gaya].klip), F(3.0f));
            native("STOP_ANIM_TASK", A(me), S(TANGAN[g_gaya].dict), S(TANGAN[g_gaya].klip), F(3.0f));
        }
        g_gaya = -1;
        main_lapis(me, MELAYANG, 1);
        g_pose = true;
        return;
    }
    native("REQUEST_ANIM_DICT", S(BADAN[gaya].dict));
    native("REQUEST_ANIM_DICT", S(TANGAN[gaya].dict));
    if (!(native("HAS_ANIM_DICT_LOADED", S(BADAN[gaya].dict)) & 0xff) || !(native("HAS_ANIM_DICT_LOADED", S(TANGAN[gaya].dict)) & 0xff)) return;
    if (g_gaya >= 0 && g_gaya != gaya) {
        native("STOP_ANIM_TASK", A(me), S(BADAN[g_gaya].dict), S(BADAN[g_gaya].klip), F(3.0f));
        native("STOP_ANIM_TASK", A(me), S(TANGAN[g_gaya].dict), S(TANGAN[g_gaya].klip), F(3.0f));
    }
    g_gaya = gaya;
    main_lapis(me, BADAN[gaya], 1);
    if (!g_nembak) main_lapis(me, TANGAN[gaya], 49);
    if (gaya == NGEBUT) {  // dive_glide ditahan diem
        native("SET_ENTITY_ANIM_CURRENT_TIME", A(me), S("swimming@scuba"), S("dive_glide"), F(1.0f));
        native("SET_ENTITY_ANIM_SPEED", A(me), S("swimming@scuba"), S("dive_glide"), F(0.0f));
    }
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
static const char* BANGUN = "get_up@directional@movement@from_knees@action";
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

static void suara(const char* nama, const char* set) {
    native("PLAY_SOUND_FRONTEND", A(-1), S(nama), S(set), A(1));
}

static void kebalMati(int me) {
    native("SET_PLAYER_INVINCIBLE", A(native("PLAYER_ID")), A(0));
    native("SET_ENTITY_PROOFS", A(me), A(0), A(0), A(0), A(0), A(0), A(0), A(0), A(0));
    native("SET_PED_CAN_RAGDOLL", A(me), A(1));
    native("SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT", A(me), A(1));
}

static void matiApi() {
    for (int& h : g_api) { if (h) native("STOP_PARTICLE_FX_LOOPED", A(h), A(0)); h = 0; }
    for (int& h : g_ekor) { if (h) native("STOP_PARTICLE_FX_LOOPED", A(h), A(0)); h = 0; }
}

static void matikan(int me) {
    g_on = false;
    g_mendarat = false;
    g_slam = 0;
    g_boost = false;
    g_turun = false;
    g_sampai = 0;
    native("ANIMPOSTFX_STOP", S("RaceTurbo"));  // jangan sampe blur nyangkut
    native("SET_PED_CAN_RAGDOLL", A(me), A(1));
    matiApi();
    if (g_pose) native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
    g_pose = false;
    g_gaya = -1;
    g_layang = false;
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(1));
}

// ===== Kekuatan: animasi diambil dari MK47.ini =====
struct Senjata { const char* nama; const char* dict; const char* klip; const char* peluru; int jeda, damage, tulang[2]; };
static const Senjata SENJATA[] = {
    { "Repulsor", "anim@mp_player_intincarsurrenderstd@ps@", "idle_a_fp", "WEAPON_RAYPISTOL", 250, 200, { 18905, 57005 } },
    { "Uni Beam", "timetable@tracy@ig_9_11@", "base_jimmy", "WEAPON_RAILGUN", 120, 300, { 24818, 0 } },
    { "Laser", "anim@mp_player_intincarsurrenderstd@ps@", "idle_a_fp", "WEAPON_RAYPISTOL", 100, 60, { 57005, 0 } },
    { "Missile", "missexile2switch", "ig_4_switch_trev_to_franklin_loop_fra", "WEAPON_RPG", 600, 200, { 45509, 40269 } },
    { "Magnet", "anim@mp_player_intcelebrationmale@air_synth", "air_synth", "WEAPON_RAYPISTOL", 0, 0, { 57005, 0 } },
};
static int g_pilih = 0, g_tembak = 0, g_tangan = 0;
static const Senjata* g_anim = nullptr;  // animasi nembak yang lagi jalan

static bool vektor(const char* nama, const uint64_t* in, int n, float* v) {
    uint64_t out[8] = {0};
    if (!g_call(nama, in, n, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&v[i], &out[i], 4);
    return true;
}

static float angka(const char* nama, int ent) {
    const uint64_t in[] = { A(ent) };
    uint64_t out[8] = {0};
    float v = 0;
    if (g_call(nama, in, 1, out)) memcpy(&v, &out[0], 4);
    return v;
}

static int g_kenaEnt = 0;  // entity yang kena probe terakhir

// Titik yang kena di garis a -> b. false = gak kena apa-apa
static bool kena(int me, const float* a, const float* b, float* titik) {
    int h = native("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE", F(a[0]), F(a[1]), F(a[2]), F(b[0]), F(b[1]), F(b[2]), A(-1), A(me), A(7));
    uint64_t hit = 0, ent = 0, ujung[3] = {0}, normal[3] = {0};
    int status = native("GET_SHAPE_TEST_RESULT", A(h), (uint64_t)(uintptr_t)&hit, (uint64_t)(uintptr_t)ujung,
                        (uint64_t)(uintptr_t)normal, (uint64_t)(uintptr_t)&ent);
    if (status != 2 || !(hit & 0xff)) return false;
    for (int i = 0; i < 3; i++) memcpy(&titik[i], &ujung[i], 4);
    g_kenaEnt = (int)ent;
    return true;
}

static void stopTembak(int me) {
    if (g_anim) native("STOP_ANIM_TASK", A(me), S(g_anim->dict), S(g_anim->klip), F(3.0f));
    g_anim = nullptr;
}

// Sinar repulsor: digambar tiap frame selama g_sinar belum lewat
static int g_sinar = 0, g_sinarTulang = 0;
static int g_tebal = 2;
static bool g_merah = false;  // true = laser
static float g_ujung[3];

static void ptfx(const char* nama, const float* p, float skala) {
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    native("USE_PARTICLE_FX_ASSET", S("core"));
    native("START_PARTICLE_FX_NON_LOOPED_AT_COORD", S(nama), F(p[0]), F(p[1]), F(p[2]), F(0.0f), F(0.0f), F(0.0f), F(skala), A(0), A(0), A(0));
}

static void sinar(int me, int now) {
    if (now >= g_sinar) return;
    float a[3];
    const uint64_t in[] = { A(me), A(g_sinarTulang), F(0.0f), F(0.0f), F(0.0f) };
    if (!vektor("GET_PED_BONE_COORDS", in, 5, a)) return;
    // sinar putih menyala kayak di video: inti putih, pinggiran kuning pucat
    for (int i = -g_tebal * 2; i <= g_tebal * 2; i++) {
        float g = i * 0.01f;
        bool inti = abs(i) <= g_tebal;
        native("DRAW_LINE", F(a[0]), F(a[1]), F(a[2] + g), F(g_ujung[0]), F(g_ujung[1]), F(g_ujung[2] + g), A(255), A(inti ? 255 : 225), A(inti ? 255 : 160), A(inti ? 255 : 140));
        native("DRAW_LINE", F(a[0] + g), F(a[1]), F(a[2]), F(g_ujung[0] + g), F(g_ujung[1]), F(g_ujung[2]), A(255), A(inti ? 255 : 225), A(inti ? 255 : 160), A(inti ? 255 : 140));
    }
    native("DRAW_LIGHT_WITH_RANGE", F(a[0]), F(a[1]), F(a[2]), A(255), A(240), A(200), F(6.0f), F(15.0f));  // silau di tangan
    native("DRAW_LIGHT_WITH_RANGE", F(g_ujung[0]), F(g_ujung[1]), F(g_ujung[2]), A(255), A(220), A(150), F(6.0f), F(12.0f));
}

// Superhero landing: debu, hantaman, kamera getar
static void hantam(int me) {
    float p[3];
    const uint64_t in[] = { A(me), A(1) };
    if (!vektor("GET_ENTITY_COORDS", in, 2, p)) return;
    p[2] -= 1.0f;
    ptfx("veh_sub_crush", p, 4.0f);
    ptfx("ent_amb_stoner_landing", p, 4.0f);
    native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.4f));
}

static void ledakan(float x, float y, float z, int jenis) {
    native("ADD_EXPLOSION", F(x), F(y), F(z), A(jenis), F(1.0f), A(1), A(0), F(0.6f), A(0));
}

// ===== Pukulan pendorong (cuma di darat) =====
static const char* TINJU = "melee@unarmed@streamed_core";
static int g_sasaran = 0, g_kenaPada = 0, g_jedaTinju = 0, g_apiTinju = 0, g_apiSelesai = 0;

static void padamTinju() {
    if (g_apiTinju) native("STOP_PARTICLE_FX_LOOPED", A(g_apiTinju), A(0));
    g_apiTinju = 0;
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

// true = lagi mode tinju, repulsor jangan jalan
static bool tinju(int me, int now) {
    native("REQUEST_ANIM_DICT", S(TINJU));
    bool tahan = native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff;
    float a[3], b[3];

    // momen tangan nyampe: mentalin, terus cari korban berikutnya
    if (g_kenaPada && now >= g_kenaPada) {
        g_kenaPada = 0;
        if (posisi(me, a) && posisi(g_sasaran, b)) {
            float dx = b[0] - a[0], dy = b[1] - a[1], j = sqrtf(dx * dx + dy * dy);
            bool mobil = native("IS_ENTITY_A_VEHICLE", A(g_sasaran)) & 0xff;
            if (j > 0.1f && j < (mobil ? 6.0f : 3.5f)) {
                if (!mobil) {
                    native("SET_PED_TO_RAGDOLL", A(g_sasaran), A(3000), A(3000), A(0), A(0), A(0), A(0));
                    native("APPLY_DAMAGE_TO_PED", A(g_sasaran), A(100), A(1), A(0));
                }
                float kuat = mobil ? 40.0f : 45.0f;  // super punch
                native("SET_ENTITY_VELOCITY", A(g_sasaran), F(dx / j * kuat), F(dy / j * kuat), F(mobil ? 8.0f : 12.0f));
                native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.15f));
            }
        }
        g_sasaran = cariOrang(me, 10.0f, g_sasaran);
    }

    if (!tahan && !g_kenaPada) g_sasaran = 0;
    int ped = g_sasaran ? g_sasaran : cariOrang(me, 3.0f, 0);
    if (!ped && !g_kenaPada && tahan) {  // gak ada orang: hajar mobil
        int m = posisi(me, a) ? cariMobil(me, a) : 0;
        if (m && posisi(m, b) && posisi(me, a) &&
            sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])) < 5.0f) ped = m;
    }
    if (!ped || !posisi(me, a) || !posisi(ped, b)) return false;
    if (!tahan) return g_kenaPada != 0;

    float dx = b[0] - a[0], dy = b[1] - a[1], j = sqrtf(dx * dx + dy * dy);
    if (g_kenaPada || j < 0.1f) return true;
    g_sasaran = ped;
    native("SET_ENTITY_HEADING", A(me), F(atan2f(-dx, dy) / 0.0174533f));
    if (j > (native("IS_ENTITY_A_VEHICLE", A(ped)) & 0xff ? 4.5f : 1.8f)) {  // nyamperin
        native("SET_ENTITY_VELOCITY", A(me), F(dx / j * 12.0f), F(dy / j * 12.0f), F(0.0f));
        return true;
    }
    if (now < g_jedaTinju) return true;
    g_jedaTinju = now + 600;
    g_kenaPada = now + 200;
    mainkan(me, TINJU, "heavy_punch_a", 600);

    padamTinju();
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff) {
        native("USE_PARTICLE_FX_ASSET", S("core"));
        g_apiTinju = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S("ent_sht_flame"), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(0.0f),
                            A(native("GET_PED_BONE_INDEX", A(me), A(57005))), F(0.3f), A(0), A(0), A(0));
        g_apiSelesai = now + 350;
    }
    return true;
}

// ===== Angkat mobil: tombol masuk kendaraan (23) = angkat / lempar =====
static int g_mobil = 0;
static const char* ANGKAT = "anim@mp_player_intuppersurrender";

static void lepasMobil(int me, float kuat) {
    if (!g_mobil) return;
    float rot[3];
    const uint64_t urut[] = { A(2) };
    native("DETACH_ENTITY", A(g_mobil), A(1), A(1));
    native("STOP_ANIM_TASK", A(me), S(ANGKAT), S("idle_a_fp"), F(3.0f));
    if (kuat > 0 && vektor("GET_GAMEPLAY_CAM_ROT", urut, 1, rot)) {
        float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
        native("SET_ENTITY_VELOCITY", A(g_mobil), F(-sinf(y) * cosf(p) * kuat), F(cosf(y) * cosf(p) * kuat), F(sinf(p) * kuat + 6.0f));
    }
    g_mobil = 0;
}

// true = tangan lagi megang mobil, jangan nembak / nonjok
static bool angkat(int me) {
    native("REQUEST_ANIM_DICT", S(ANGKAT));
    float a[3];
    if (!posisi(me, a)) return g_mobil != 0;
    if (g_mobil && !(native("DOES_ENTITY_EXIST", A(g_mobil)) & 0xff)) g_mobil = 0;

    int dekat = 0;
    if (!g_mobil && !g_on) {
        dekat = cariMobil(me, a);
        if (!dekat) return false;
    }
    if (!g_mobil && !dekat) return false;

    native("DISABLE_CONTROL_ACTION", A(0), A(23), A(1));  // biar gak malah masuk mobil
    bool tekan = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(23)) & 0xff;

    if (!g_mobil) {
        if (!tekan) return false;
        g_mobil = dekat;
        native("ATTACH_ENTITY_TO_ENTITY", A(g_mobil), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(0))),
               F(0.0f), F(0.0f), F(1.6f), F(0.0f), F(0.0f), F(90.0f), A(0), A(0), A(0), A(0), A(2), A(1));
        suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
        return true;
    }
    if (tekan || (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(24)) & 0xff)) {
        lepasMobil(me, 45.0f);
        return true;
    }
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(ANGKAT), S("idle_a_fp"), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(ANGKAT), S("idle_a_fp"), F(8.0f), F(-4.0f), A(-1), A(49), F(0.0f), A(0), A(0), A(0));
    return true;
}

// ===== Magnet: tahan serang = tarik kendaraan, arahin kamera = gerakin / hantam, lepas = jatuh =====
static int g_magnet = 0, g_jedaHantam = 0;
static float g_lajuMagnet = 0;

static void magnet(int me, int now) {
    const Senjata& w = SENJATA[4];
    native("REQUEST_ANIM_DICT", S(w.dict));
    if (!(native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff)) { g_magnet = 0; stopTembak(me); return; }

    float cam[3], rot[3];
    const uint64_t urut[] = { A(2) };
    if (!vektor("GET_GAMEPLAY_CAM_COORD", urut, 0, cam) || !vektor("GET_GAMEPLAY_CAM_ROT", urut, 1, rot)) return;
    float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
    const float arah[3] = { -sinf(y) * cosf(p), cosf(y) * cosf(p), sinf(p) };

    if (g_magnet && !(native("DOES_ENTITY_EXIST", A(g_magnet)) & 0xff)) g_magnet = 0;
    if (!g_magnet) {  // cari kendaraan di titik bidik
        float jauh[3], titik[3];
        for (int i = 0; i < 3; i++) jauh[i] = cam[i] + arah[i] * 120.0f;
        if (kena(me, cam, jauh, titik)) g_magnet = cariMobil(me, titik);
        if (!g_magnet) return;
        g_lajuMagnet = 0;
        suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
    }

    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(w.dict), S(w.klip), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(w.dict), S(w.klip), F(8.0f), F(-4.0f), A(-1), A(49), F(0.0f), A(0), A(0), A(0));
    g_anim = &w;

    float aku[3], benda[3];
    if (!posisi(me, aku) || !posisi(g_magnet, benda)) return;

    // nabrak kenceng = hantaman
    if (g_lajuMagnet > 18.0f && now >= g_jedaHantam && (native("HAS_ENTITY_COLLIDED_WITH_ANYTHING", A(g_magnet)) & 0xff)) {
        g_jedaHantam = now + 500;
        ptfx("ent_amb_stoner_landing", benda, 5.0f);
        native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.25f));
    }

    // benda ditahan 12 m di depan badan, ngikutin arah kamera
    float v[3];
    for (int i = 0; i < 3; i++) v[i] = (aku[i] + arah[i] * 12.0f - benda[i]) * 6.0f;
    float laju = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (laju > 60.0f) { for (int i = 0; i < 3; i++) v[i] *= 60.0f / laju; laju = 60.0f; }
    g_lajuMagnet = laju;
    native("SET_ENTITY_VELOCITY", A(g_magnet), F(v[0]), F(v[1]), F(v[2]));
    native("DRAW_LINE", F(aku[0]), F(aku[1]), F(aku[2] + 0.3f), F(benda[0]), F(benda[1]), F(benda[2]), A(90), A(200), A(255), A(220));
}

// ===== Laser dua tangan: tahan serang = sinar merah nyambung terus =====
static int g_laserDamage = 0, g_laserLedak = 0;

static void laser(int me, int now) {
    const Senjata& w = SENJATA[2];
    native("REQUEST_ANIM_DICT", S(w.dict));
    if (!(native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff)) { stopTembak(me); return; }
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(w.dict), S(w.klip), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(w.dict), S(w.klip), F(8.0f), F(-4.0f), A(-1), A(49), F(0.0f), A(0), A(0), A(0));
    g_anim = &w;  // tangan keangkat
    static int bunyi = 0;
    if (now - bunyi > 250) { bunyi = now; suara("Beep_Red", "DLC_HEIST_HACKING_SNAKE_SOUNDS"); }  // dengung laser
    float cam[3], rot[3], m[3];
    const uint64_t urut[] = { A(2) };
    if (!vektor("GET_GAMEPLAY_CAM_COORD", urut, 0, cam) || !vektor("GET_GAMEPLAY_CAM_ROT", urut, 1, rot)) return;
    float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
    float tujuan[3] = { cam[0] - sinf(y) * cosf(p) * 150.0f, cam[1] + cosf(y) * cosf(p) * 150.0f, cam[2] + sinf(p) * 150.0f };
    float titik[3];
    g_kenaEnt = 0;
    bool nempel = kena(me, cam, tujuan, titik);
    if (nempel) memcpy(tujuan, titik, sizeof(titik));
    if (!g_on) native("SET_ENTITY_HEADING", A(me), F(rot[2]));  // di darat badan ngadep bidikan

    const int tangan[2] = { 18905, 57005 };  // tangan kiri, kanan
    for (int t : tangan) {
        const uint64_t in[] = { A(me), A(t), F(0.0f), F(0.0f), F(0.0f) };
        if (!vektor("GET_PED_BONE_COORDS", in, 5, m)) continue;
        for (int i = -2; i <= 2; i++) {
            float g = i * 0.01f;
            native("DRAW_LINE", F(m[0]), F(m[1]), F(m[2] + g), F(tujuan[0]), F(tujuan[1]), F(tujuan[2] + g),
                   A(255), A(i == 0 ? 150 : 20), A(i == 0 ? 110 : 0), A(240));
        }
        native("DRAW_LIGHT_WITH_RANGE", F(m[0]), F(m[1]), F(m[2]), A(255), A(40), A(20), F(2.0f), F(6.0f));
    }
    native("DRAW_LIGHT_WITH_RANGE", F(tujuan[0]), F(tujuan[1]), F(tujuan[2]), A(255), A(50), A(20), F(3.0f), F(8.0f));
    if (!nempel) return;
    if (now >= g_laserDamage) {
        g_laserDamage = now + 100;
        ptfx("ent_brk_sparking_wires", tujuan, 0.8f);
        if (g_kenaEnt && (native("IS_ENTITY_A_PED", A(g_kenaEnt)) & 0xff))
            native("APPLY_DAMAGE_TO_PED", A(g_kenaEnt), A(25), A(1), A(0));
    }
    // kendaraan kena sinar = meledak (maks 1x per 0,7 detik)
    if (g_kenaEnt && now >= g_laserLedak && (native("IS_ENTITY_A_VEHICLE", A(g_kenaEnt)) & 0xff)) {
        g_laserLedak = now + 700;
        native("ADD_EXPLOSION", F(tujuan[0]), F(tujuan[1]), F(tujuan[2]), A(0), F(1.0f), A(1), A(0), F(0.3f), A(0));
    }
}

// ===== Cekik orang: serang = angkat, serang lagi = putusin pala, tombol 23 = lempar =====
static int g_orang = 0;
static int g_putusPada = 0;  // waktu pala ilang (0 = belum)

static void lepasOrang(int me) {
    g_putusPada = 0;
    if (!g_orang) return;
    if (native("DOES_ENTITY_EXIST", A(g_orang)) & 0xff) {
        native("DETACH_ENTITY", A(g_orang), A(1), A(1));
        native("SET_PED_TO_RAGDOLL", A(g_orang), A(4000), A(4000), A(0), A(0), A(0), A(0));
    }
    g_orang = 0;
}

// Cara yang sama kayak Gore.so: EXPLODE_PED_HEAD + semburan darah di leher
static void putusPala(int ped) {
    native("EXPLODE_PED_HEAD", A(ped), A(native("GET_HASH_KEY", S("WEAPON_PISTOL"))));
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff) {
        native("USE_PARTICLE_FX_ASSET", S("core"));
        native("START_PARTICLE_FX_NON_LOOPED_ON_PED_BONE", S("ent_sht_blood"), A(ped), F(0.0f), F(0.0f), F(0.0f),
               F(0.0f), F(0.0f), F(0.0f), A(39317), F(2.0f), A(0), A(0), A(0));
    }
}

// true = tangan lagi dipake buat orang
static bool pegangOrang(int me) {
    static bool tungguLepas = false;  // abis mutusin, jangan langsung nembak / nonjok
    if (tungguLepas) {
        if (native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff) return true;
        tungguLepas = false;
    }
    if (g_orang && !(native("DOES_ENTITY_EXIST", A(g_orang)) & 0xff)) lepasOrang(me);
    bool serang = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(24)) & 0xff;

    if (!g_orang) {  // serang ke-1 = ambil (laser & magnet tetep jalan biasa)
        if (!serang || g_pilih == 2 || g_pilih == 4) return false;
        int dekat = cariOrang(me, 3.0f, 0);
        if (!dekat) return false;
        g_orang = dekat;
        native("CLEAR_PED_TASKS_IMMEDIATELY", A(g_orang));
        native("ATTACH_ENTITY_TO_ENTITY", A(g_orang), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(0))),
               F(0.2f), F(0.55f), F(0.25f), F(0.0f), F(0.0f), F(180.0f), A(0), A(0), A(0), A(1), A(2), A(1));
        suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
        return true;
    }
    int now = native("GET_GAME_TIMER");
    if (serang && !g_putusPada) g_putusPada = now + 900;  // serang ke-2 = mulai geter
    if (g_putusPada) {
        native("DISABLE_CONTROL_ACTION", A(0), A(23), A(1));
        if (now >= g_putusPada) {  // abis geter, pala ilang
            putusPala(g_orang);
            suara("TIMER_STOP", "HUD_MINI_GAME_SOUNDSET");
            native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.2f));
            lepasOrang(me);
            tungguLepas = true;
            return true;
        }
        // tangan tetep di leher, geter dikit bareng orangnya
        const float g = (now / 40) % 2 ? 0.015f : -0.015f;
        native("ATTACH_ENTITY_TO_ENTITY", A(g_orang), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(0))),
               F(0.2f + g), F(0.55f), F(0.25f), F(0.0f), F(0.0f), F(180.0f), A(0), A(0), A(0), A(1), A(2), A(1));
        native("SET_IK_TARGET", A(me), A(4), A(g_orang), A(39317), F(g), F(0.0f), F(0.0f), A(0), A(200), A(200));
        return true;
    }
    native("DISABLE_CONTROL_ACTION", A(0), A(23), A(1));
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(23)) & 0xff) {  // masuk kendaraan = lempar
        int ped = g_orang;
        float h = angka("GET_ENTITY_HEADING", me) * 0.0174533f;
        lepasOrang(me);
        native("SET_ENTITY_VELOCITY", A(ped), F(-sinf(h) * 30.0f), F(cosf(h) * 30.0f), F(8.0f));
        return true;
    }
    // tangan kanan doang yang megang leher (IK lengan kanan, dipanggil tiap frame)
    native("SET_IK_TARGET", A(me), A(4), A(g_orang), A(39317), F(0.0f), F(0.0f), F(0.0f), A(0), A(200), A(200));
    return true;
}

// Tahan tombol serang = nembak, tombol bidik = ganti senjata
static void kekuatan(int me, int now) {
    sinar(me, now);
    for (int c : {24, 25, 26, 140, 141, 142, 257}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(25)) & 0xff) {
        stopTembak(me);
        g_pilih = (g_pilih + 1) % 5;
        g_magnet = 0;
        suara("SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET");
        native("BEGIN_TEXT_COMMAND_THEFEED_POST", S("STRING"));
        native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(SENJATA[g_pilih].nama));
        native("END_TEXT_COMMAND_THEFEED_POST_TICKER", A(0), A(0));
    }
    if (!g_mobil && pegangOrang(me)) { stopTembak(me); g_magnet = 0; return; }
    if (g_pilih == 4 && !g_mobil) { magnet(me, now); return; }
    if (angkat(me)) { stopTembak(me); return; }
    if (g_pilih == 2) { laser(me, now); return; }
    // di darat & ada orang deket = nonjok, bukan nembak
    if (!g_on && tinju(me, now)) { stopTembak(me); return; }
    const Senjata& w = SENJATA[g_pilih];
    int hash = native("GET_HASH_KEY", S(w.peluru));
    native("REQUEST_ANIM_DICT", S(w.dict));
    native("REQUEST_WEAPON_ASSET", A(hash), A(31), A(0));
    if (!(native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff)) { stopTembak(me); return; }
    if (!(native("HAS_ANIM_DICT_LOADED", S(w.dict)) & 0xff) || !(native("HAS_WEAPON_ASSET_LOADED", A(hash)) & 0xff)) return;

    // flag 49 = badan atas doang, jadi pose terbang tetep jalan
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(w.dict), S(w.klip), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(w.dict), S(w.klip), F(8.0f), F(-4.0f), A(-1), A(49), F(0.0f), A(0), A(0), A(0));
    if (!g_anim) g_tembak = now + 300;  // tunggu tangan keangkat
    g_anim = &w;
    if (now < g_tembak) return;
    g_tembak = now + w.jeda;

    float cam[3], rot[3], asal[3];
    const uint64_t urut[] = { A(2) };
    if (!vektor("GET_GAMEPLAY_CAM_COORD", urut, 0, cam) || !vektor("GET_GAMEPLAY_CAM_ROT", urut, 1, rot)) return;
    float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
    float tujuan[3] = { cam[0] - sinf(y) * cosf(p) * 200.0f, cam[1] + cosf(y) * cosf(p) * 200.0f, cam[2] + sinf(p) * 200.0f };

    float titik[3];
    if (kena(me, cam, tujuan, titik)) memcpy(tujuan, titik, sizeof(titik));

    int tulang = w.tulang[w.tulang[1] ? (g_tangan ^= 1) : 0];
    const uint64_t in[] = { A(me), A(tulang), F(0.0f), F(0.0f), F(0.0f) };
    if (!vektor("GET_PED_BONE_COORDS", in, 5, asal)) return;
    // maju dikit biar gak nembak badan sendiri
    float d[3] = { tujuan[0] - asal[0], tujuan[1] - asal[1], tujuan[2] - asal[2] };
    float pj = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (pj < 1.0f) return;
    for (int i = 0; i < 3; i++) asal[i] += d[i] / pj * 0.6f;

    native("SHOOT_SINGLE_BULLET_BETWEEN_COORDS", F(asal[0]), F(asal[1]), F(asal[2]), F(tujuan[0]), F(tujuan[1]), F(tujuan[2]),
           A(w.damage), A(1), A(hash), A(me), A(1), A(0), F(-1.0f));

    if (g_pilih == 3) {  // hujan misil: ikut ngejar 3 orang di sekitar
        uint64_t daftar[34] = {16};
        int n = native("GET_PED_NEARBY_PEDS", A(me), (uint64_t)(uintptr_t)daftar, A(-1)), kirim = 0;
        float aku[3], b[3];
        if (posisi(me, aku)) for (int i = 0; i < n && i < 16 && kirim < 3; i++) {
            int ped = (int)daftar[i + 1];
            if (!ped || ped == me || (native("IS_PED_DEAD_OR_DYING", A(ped), A(1)) & 0xff) || !posisi(ped, b)) continue;
            float jx = b[0] - aku[0], jy = b[1] - aku[1];
            if (jx * jx + jy * jy < 100.0f) continue;  // kedeketan, bahaya
            native("SHOOT_SINGLE_BULLET_BETWEEN_COORDS", F(aku[0]), F(aku[1]), F(aku[2] + 1.3f + kirim * 0.3f), F(b[0]), F(b[1]), F(b[2]),
                   A(w.damage), A(1), A(hash), A(me), A(1), A(0), F(-1.0f));
            kirim++;
        }
    }

    if (g_pilih == 0 && pj > 8.0f) {  // repulsor meledak di titik kena (kalau gak kedeketan)
        ledakan(tujuan[0], tujuan[1], tujuan[2], 1);
        ptfx("exp_grd_plane_post", tujuan, 2.0f);
    }

    if (g_pilih == 3) suara("CHECKPOINT_PERFECT", "HUD_MINI_GAME_SOUNDSET");  // misil
    else if (g_pilih == 0) suara("Whoosh_1s_L_to_R", "MP_LOBBY_SOUNDS");       // repulsor
    else if (g_pilih == 1) { static int bunyi = 0; if (now - bunyi > 400) { bunyi = now; suara("Hit", "RESPAWN_ONLINE_SOUNDSET"); } }

    if (g_pilih <= 1) {  // repulsor, uni beam punya sinar
        g_merah = false;
        g_tebal = g_pilih == 1 ? 6 : 2;  // uni beam paling gede
        g_sinar = now + 120;
        g_sinarTulang = tulang;
        memcpy(g_ujung, tujuan, sizeof(g_ujung));  // sinar berhenti di target
        ptfx("exp_grd_plane_post", tujuan, 1.0f);
        ptfx("ent_brk_sparking_wires", asal, 0.6f);
    }
}

// ===== HUD Iron Man =====
static void kotak(float x, float y, float w, float h, int cr, int cg, int cb, int ca) {
    native("DRAW_RECT", F(x), F(y), F(w), F(h), A(cr), A(cg), A(cb), A(ca), A(0));
}

static void tulis(const char* t, float x, float y, float skala) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(skala), F(skala));
    native("SET_TEXT_COLOUR", A(210), A(235), A(255), A(230));
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(t));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}



// lingkaran dari titik-titik kecil. putar = geser sudut, bolong = tiap titik ke-n dilewat
static void cincin(float cx, float cy, float r, float rasio, int n, float putar, int bolong, float tebal, int cr, int cg, int cb, int ca) {
    for (int i = 0; i < n; i++) {
        if (bolong && i % bolong == 0) continue;
        float t = putar + i * 6.2831853f / n;
        kotak(cx + cosf(t) * r / rasio, cy + sinf(t) * r, tebal / rasio, tebal, cr, cg, cb, ca);
    }
}

// HUD ala video: meteran ketinggian di kiri, radar biru kiri bawah, cincin merah di kanan
static void hud(int me) {
    native("HIDE_HUD_COMPONENT_THIS_FRAME", A(14));  // crosshair bawaan
    float rasio = 1.7778f;
    uint64_t out[8] = {0};
    const uint64_t in[] = { A(0) };
    if (g_call("GET_ASPECT_RATIO", in, 1, out)) memcpy(&rasio, &out[0], 4);
    if (rasio < 1.0f || rasio > 3.0f) rasio = 1.7778f;
    const float putar = native("GET_GAME_TIMER") * 0.001f;
    const float v = angka("GET_ENTITY_SPEED", me) * 3.6f;
    float h = angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", me);
    if (h < 1.5f) h = 0;
    char teks[32];

    // bidikan bulat
    cincin(0.5f, 0.5f, 0.022f, rasio, 20, putar, 5, 0.004f, 200, 230, 255, 220);
    kotak(0.5f, 0.5f, 0.004f / rasio, 0.004f, 255, 255, 255, 255);

    // kiri: batang ketinggian + cincin kecil di atasnya
    cincin(0.05f, 0.09f, 0.055f, rasio, 36, -putar, 6, 0.005f, 190, 220, 255, 200);
    cincin(0.05f, 0.09f, 0.032f, rasio, 24, putar * 2, 0, 0.003f, 190, 220, 255, 150);
    const float isi = h > 200.0f ? 1.0f : h / 200.0f;
    kotak(0.035f, 0.34f, 0.008f, 0.36f, 150, 200, 255, 60);
    kotak(0.035f, 0.52f - 0.18f * isi, 0.008f, 0.36f * isi, 210, 235, 255, 220);
    for (int i = 0; i <= 8; i++) kotak(0.047f, 0.16f + i * 0.045f, 0.008f, 0.002f, 190, 220, 255, 180);
    snprintf(teks, sizeof(teks), "ALT %d", (int)h);
    kotak(0.085f, 0.17f, 0.075f, 0.04f, 60, 120, 200, 110);
    tulis(teks, 0.052f, 0.155f, 0.32f);

    // kiri bawah: radar biru
    cincin(0.09f, 0.78f, 0.14f, rasio, 60, 0, 10, 0.005f, 120, 180, 255, 150);
    cincin(0.09f, 0.78f, 0.095f, rasio, 40, putar * 0.5f, 4, 0.004f, 120, 180, 255, 110);
    for (int i = 1; i <= 8; i++)  // garis sapuan muter
        kotak(0.09f + cosf(putar * 2) * i * 0.0165f / rasio, 0.78f + sinf(putar * 2) * i * 0.0165f, 0.004f / rasio, 0.004f, 190, 225, 255, 200);

    // kanan: cincin merah berlapis, reaktor di tengah
    const float cx = 0.92f, cy = 0.5f;
    cincin(cx, cy, 0.19f, rasio, 70, putar * 0.3f, 12, 0.006f, 235, 60, 60, 190);
    cincin(cx, cy, 0.15f, rasio, 56, -putar * 0.6f, 3, 0.004f, 255, 110, 100, 150);
    cincin(cx, cy, 0.10f, rasio, 40, putar, 8, 0.007f, 235, 60, 60, 170);
    cincin(cx, cy, 0.055f, rasio, 30, -putar * 2, 0, 0.005f, 255, 210, 210, 220);
    cincin(cx, cy, 0.028f, rasio, 16, putar, 0, 0.012f, 220, 245, 255, 240);  // reaktor
    kotak(cx, cy, 0.03f / rasio, 0.03f, 255, 255, 255, 230);
    tulis(SENJATA[g_pilih].nama, cx - 0.035f, cy + 0.2f, 0.4f);

    // kanan atas: data armor
    kotak(0.88f, 0.14f, 0.13f, 0.15f, 30, 70, 130, 110);
    snprintf(teks, sizeof(teks), "SPEED %d", (int)v);
    tulis(teks, 0.825f, 0.07f, 0.32f);
    snprintf(teks, sizeof(teks), "ARMOR %d", native("GET_PED_ARMOUR", A(me)));
    tulis(teks, 0.825f, 0.115f, 0.32f);
    snprintf(teks, sizeof(teks), "HEALTH %d", native("GET_ENTITY_HEALTH", A(me)) - 100);
    tulis(teks, 0.825f, 0.16f, 0.32f);
}

// Idle diem Iron Man (iron_man_idle.ycd): cuma pas pake armor, di darat, gak ngapa-ngapain
static bool g_idle = false;
static void idleDiem(int me, int now) {
    static int terakhirGerak = 0;
    const char* D = "iron_man_idle";
    bool sibuk = !g_suit || g_on || g_berubah || g_lepas || g_anim || g_mobil || g_orang || g_magnet
        || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) || (native("IS_PED_RAGDOLL", A(me)) & 0xff);
    for (int c : { 30, 31 })  // analog gerak, lewat 0.15 = lagi jalan
        if ((native("GET_CONTROL_NORMAL", A(0), A(c)) & 0x7fffffff) > 0x3e19999a) sibuk = true;
    for (int c : { 21, 22, 23, 24, 25 })  // lari, lompat, naik kendaraan, serang, bidik
        if (native("IS_DISABLED_CONTROL_PRESSED", A(0), A(c)) & 0xff) sibuk = true;
    if (sibuk) {
        terakhirGerak = now;
        if (g_idle) native("STOP_ANIM_TASK", A(me), S(D), S(D), F(4.0f));
        g_idle = false;
        return;
    }
    if (now - terakhirGerak < 700) return;  // tunggu bener-bener diem
    native("REQUEST_ANIM_DICT", S(D));
    if (!(native("HAS_ANIM_DICT_LOADED", S(D)) & 0xff)) return;
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(D), S(D), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(D), S(D), F(4.0f), F(-4.0f), A(-1), A(1), F(0.0f), A(0), A(0), A(0));
    g_idle = true;
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_on = g_suit = false;
    g_berubah = g_lepas = 0;
    g_anim = nullptr;
    g_sasaran = g_kenaPada = g_jedaTinju = g_apiTinju = 0;
    g_pilih = g_tembak = g_sinar = g_mobil = g_magnet = 0;
    g_slam = g_orang = g_putusPada = g_laserDamage = g_laserLedak = 0;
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
            suara("FocusIn", "HintCamSounds");
        }
    }
    native("REQUEST_ANIM_DICT", S(BERUBAH));
    native("REQUEST_ANIM_DICT", S(JONGKOK));
    native("REQUEST_ANIM_DICT", S(BANGUN));
    // Abis animasi baru ganti skin
    if (g_berubah && now >= g_berubah) {
        g_berubah = 0;
        g_suit = !g_suit;
        if (!g_suit) {
            native("SET_ENTITY_INVINCIBLE", A(me), A(0));
            kebalMati(me);
            native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(native("PLAYER_ID")), F(1.0f));
            native("RESET_PED_MOVEMENT_CLIPSET", A(me), F(0.25f));
            native("DISABLE_PED_PAIN_AUDIO", A(me), A(0));
            native("GIVE_WEAPON_TO_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))), A(1), A(0), A(0));
        }
    }
    if (g_suit && (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(22)) & 0xff)) {
        if (g_ketuk && now - g_ketuk < 600) {
            g_ketuk = 0;
            g_sampai = 0;
            if (g_on) g_mendarat = true;  // turun dulu, baru mati
            else if (!g_lepas) {  // ancang-ancang
                if (siap("iron_man_loncat")) { mainkan(me, "iron_man_loncat", "iron_man_loncat", 1000); g_lepas = now + 420; }
                else { mainkan(me, JONGKOK, "base", 600); g_lepas = now + 600; }
            }
        } else g_ketuk = now;
    }
    if (g_ketuk && now - g_ketuk >= 600) {
        g_ketuk = 0;
    }
    if (g_lepas && now >= g_lepas) {
        g_lepas = 0;
        g_on = true;
        g_mendarat = false;
        suara("Hit", "RESPAWN_ONLINE_SOUNDSET");
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(15.0f));
    }
    if (g_apiTinju && now >= g_apiSelesai) padamTinju();
    skin();
    me = native("PLAYER_PED_ID");  // id ped berubah abis ganti model
    if (g_suit) {
        siap("iron_man_loncat");  // load duluan
        siap(MELAYANG.dict);
        native("SET_ENTITY_INVINCIBLE", A(me), A(1));
        native("SET_EXPLOSIVE_AMMO_THIS_FRAME", A(pl));
        native("SET_EXPLOSIVE_MELEE_THIS_FRAME", A(pl));
        // gaya jalan armor, dari paket EndGame
        native("REQUEST_ANIM_SET", S("move_m@muscle@a"));
        if (native("HAS_ANIM_SET_LOADED", S("move_m@muscle@a")) & 0xff)
            native("SET_PED_MOVEMENT_CLIPSET", A(me), S("move_m@muscle@a"), F(0.25f));
        // lari cepet (cuma di darat)
        if (!g_on) {
            native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(pl), F(1.25f));  // cepet tapi wajar
            if (native("IS_PED_RUNNING", A(me)) & 0xff || native("IS_PED_SPRINTING", A(me)) & 0xff)
                native("SET_PED_MOVE_RATE_OVERRIDE", A(me), F(1.25f));
        }
        if (!g_berubah && !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) kekuatan(me, now);
        hud(me);
        // god mode: peluru, api, ledakan, tabrakan, pukulan, air
        native("SET_PLAYER_INVINCIBLE", A(pl), A(1));
        native("SET_ENTITY_PROOFS", A(me), A(1), A(1), A(1), A(1), A(1), A(1), A(1), A(1));
        native("SET_PED_CAN_RAGDOLL", A(me), A(0));
        native("SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT", A(me), A(0));
        // kalau game mulai nganggep jatuh, langsung melayang
        if (!g_on && !g_lepas && !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) &&
            (native("IS_PED_FALLING", A(me)) & 0xff) && angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", me) > 3.0f) {
            native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
            g_on = true;
            g_mendarat = false;
        }
        // gak ada teriak & parasut selama pake armor
        native("DISABLE_PED_PAIN_AUDIO", A(me), A(1));
        native("REMOVE_WEAPON_FROM_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))));
        if ((native("IS_PED_IN_PARACHUTE_FREE_FALL", A(me)) & 0xff) || native("GET_PED_PARACHUTE_STATE", A(me)) > 0)
            native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
    } else { g_magnet = 0; stopTembak(me); lepasMobil(me, 0.0f); lepasOrang(me); }
    idleDiem(me, now);
    if (!g_on || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) return;

    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    for (int c : {21, 22}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));

    static int mulaiPenuh = 0;
    if (-analog(31) > 0.9f) { if (!mulaiPenuh) mulaiPenuh = now; }
    else mulaiPenuh = 0;
    bool tadi = g_boost;
    g_boost = mulaiPenuh && now - mulaiPenuh > 1500;
    // blur sekilas cuma pas awal ngebut
    static int blurSelesai = 0;
    if (g_boost && !tadi) {
        native("ANIMPOSTFX_PLAY", S("RaceTurbo"), A(0), A(0));
        blurSelesai = now + 700;
        suara("1st_Person_Transition", "PLAYER_SWITCH_CUSTOM_SOUNDSET");
    }
    if (blurSelesai && now >= blurSelesai) {
        blurSelesai = 0;
        native("ANIMPOSTFX_STOP", S("RaceTurbo"));
    }
    // ambang masuk 0.5, keluar 0.25, biar pose gak kedip-kedip
    static bool ngebut = false;
    float dorong = -analog(31);
    const bool sebelum = ngebut;
    ngebut = ngebut ? dorong > 0.25f : dorong > 0.5f;
    if (ngebut && !sebelum) suara("Whoosh_1s_R_to_L", "MP_LOBBY_SOUNDS");
    native("SET_PED_CAN_RAGDOLL", A(me), A(0));  // biar animasi gak keputus
    int gaya = DIAM;
    if (g_mendarat) gaya = TURUN;
    else if (ngebut) gaya = g_boost ? NGEBUT : MAJU;
    else if (dorong < -0.25f) gaya = MUNDUR;
    else if (analog(22) > 0.5f) gaya = NAIK;
    g_nembak = g_anim != nullptr || g_mobil || g_orang;
    pose(me, gaya);

    // Mendarat: abis lompat 2x, atau tahan lari pas udah deket tanah
    const uint64_t siapa[] = { A(me) };
    uint64_t hasil[8] = {0};
    float tinggi = 100.0f;
    if (g_call("GET_ENTITY_HEIGHT_ABOVE_GROUND", siapa, 1, hasil)) memcpy(&tinggi, &hasil[0], 4);
    // api nyala cuma pas di udara, atau lagi mau lepas landas
    nos(me);  // selama terbang api nyala terus, diem atau pelan juga
    // Lari = saklar turun. Lompat juga ngerem
    // Tahan lompat (lebih dari 0,6 detik) = naik
    static int tahanSejak = 0;
    if (analog(22) <= 0.5f) tahanSejak = 0;
    else if (!tahanSejak) tahanSejak = now;
    const bool naikTahan = tahanSejak && now - tahanSejak > 600;
    if (naikTahan) g_sampai = 0;
    // Tahan lari = turun terus, lepas = melayang lagi
    g_turun = g_on && !naikTahan && (native("IS_DISABLED_CONTROL_PRESSED", A(0), A(21)) & 0xff);
    if (g_turun) g_mendarat = false;
    char cek[64];
    snprintf(cek, sizeof(cek), "V27 melayang:%d loncat:%d", siap(MELAYANG.dict), siap("iron_man_loncat"));
    tulis(cek, 0.02f, 0.94f, 0.35f);

    // Terbang + tombol masuk kendaraan = hantam tanah, meledak
    if (!g_mobil && !g_orang) {
        native("DISABLE_CONTROL_ACTION", A(0), A(23), A(1));
        if (!g_slam && tinggi > 4.0f && (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(23)) & 0xff)) {
            g_slam = now;
            suara("1st_Person_Transition", "PLAYER_SWITCH_CUSTOM_SOUNDSET");
        }
    }
    if (g_slam) {
        float p[3] = {0, 0, 0}, t[3];
        posisi(me, p);
        const float bawah[3] = { p[0], p[1], p[2] - 4.0f };
        if (tinggi < 2.5f || kena(me, p, bawah, t) || now - g_slam > 6000) {
            native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
            matikan(me);
            hantam(me);
            suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
            ledakan(p[0], p[1], p[2] - 1.0f, 4);
            for (int i = 0; i < 6; i++) {  // cincin ledakan 4 m
                float r = i * 1.0472f;
                ledakan(p[0] + cosf(r) * 4.0f, p[1] + sinf(r) * 4.0f, p[2] - 0.8f, 1);
            }
            mainkan(me, BANGUN, "getup_r_0", 1200);
            return;
        }
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(-60.0f));
        return;
    }

    if (tinggi < 2.0f && g_mendarat) {
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
        matikan(me);
        hantam(me);
        suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
        mainkan(me, BANGUN, "getup_r_0", 1200);  // mendarat terus bangkit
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

    float maju = -analog(31) * (g_boost ? 70.0f : 45.0f);
    float naik = (naikTahan ? 15.0f : 0.0f);  // tahan lompat = naik, klik lari = turun dikit
    // nengok bawah = tetep terbang datar. turun cuma pake tombol lari
    if (pitch < 0.0f) pitch = 0.0f;
    // tahan lari: diem = turun pelan, maju / ngebut = turunnya secepat terbangnya
    const float turun = fabsf(maju) > 6.0f ? fabsf(maju) : 6.0f;
    const float mau[3] = { -sinf(yaw) * cosf(pitch) * maju, cosf(yaw) * cosf(pitch) * maju, g_turun ? -turun : sinf(pitch) * maju + naik };
    static float v[3] = {0, 0, 0};
    static int terakhir = 0;
    if (now - terakhir > 200) v[0] = v[1] = v[2] = 0;  // baru mulai terbang
    terakhir = now;
    for (int i = 0; i < 3; i++) v[i] += (mau[i] - v[i]) * (i == 2 && mau[2] == 0.0f ? 0.3f : 0.08f);  // rem turun lebih pakem  // makin kecil makin licin
    // jarak ke apa pun di bawah (atap juga, bukan cuma tanah)
    float pos[3] = {0, 0, 0}, titik[3];
    if (posisi(me, pos)) {
        const float bawah[3] = { pos[0], pos[1], pos[2] - 40.0f };
        if (kena(me, pos, bawah, titik) && pos[2] - titik[2] < tinggi) tinggi = pos[2] - titik[2];
        // ada tembok / tanah di depan arah gerak: rem
        float laj = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (laj > 1.0f) {
            const float pj = 3.0f + laj * 0.4f;
            const float depan[3] = { pos[0] + v[0] / laj * pj, pos[1] + v[1] / laj * pj, pos[2] + v[2] / laj * pj };
            if (kena(me, pos, depan, titik)) {
                float j = sqrtf((titik[0] - pos[0]) * (titik[0] - pos[0]) + (titik[1] - pos[1]) * (titik[1] - pos[1]) + (titik[2] - pos[2]) * (titik[2] - pos[2]));
                float sisa = j > 3.0f ? (j - 3.0f) / pj : 0.0f;
                for (int i = 0; i < 3; i++) v[i] *= sisa;
            }
        }
    }
    // makin deket bawah makin pelan turunnya, mentok melayang di 2,5 m
    bool rendah = tinggi < 8.0f;
    float batas = (2.5f - tinggi) * (tinggi < 2.5f ? 3.0f : 1.2f);
    if (v[2] < batas) v[2] = batas;
    if (native("IS_PED_RAGDOLL", A(me)) & 0xff) native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
    native("SET_ENTITY_VELOCITY", A(me), F(v[0]), F(v[1]), F(v[2]));

    // Diem = tegak. Ngebut = badan rebah, kepala di depan (ikut naik/nukik kamera)
    static float miring = 0;
    float laju = maju / 45.0f;
    static float guling = 0;  // badan ikut miring pas belok
    guling += ((g_boost ? analog(30) * 25.0f : 0.0f) - guling) * 0.08f;
    // dive_glide udah posisi rebah, jadi cukup ikut miring kamera
    float target = g_boost ? pitch / 0.0174533f : laju * -12.0f;  // pelan: condong dikit
    if (target < -60.0f) target = -60.0f;  // jangan sampe nungging kebalik
    if (rendah && target < 0.0f) target = 0.0f;
    if (g_turun && g_boost && !rendah) target = -30.0f;  // nukik dikit pas turun ngebut
    miring += (target - miring) * 0.12f;  // pelan-pelan biar halus
    native("SET_ENTITY_ROTATION", A(me), F(miring), F(guling), F(yaw / 0.0174533f), A(2), A(1));
}

EXPORT void luvhub_plugin_unload() {
    if (g_call) {
        int me = native("PLAYER_PED_ID");
        stopTembak(me);
        padamTinju();
        lepasMobil(me, 0.0f);
        lepasOrang(me);
        if (g_on) matikan(me);
        if (g_suit) {
            native("SET_ENTITY_INVINCIBLE", A(me), A(0));
            kebalMati(me);
            native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(native("PLAYER_ID")), F(1.0f));
            native("RESET_PED_MOVEMENT_CLIPSET", A(me), F(0.25f));
        }
    }
    g_call = nullptr;
}
