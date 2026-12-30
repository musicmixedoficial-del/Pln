// Armor terbang: terbang, kebal, pukulan & peluru meledak. Plugin berdiri sendiri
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

#include <math.h>
#include <initializer_list>

static bool g_on = false;
static int g_ketuk = 0;
static int g_api[4] = {0, 0, 0, 0};
static int g_ekor[4] = {0, 0, 0, 0};  // semburan + jejak di kaki
static bool g_pose = false, g_mendarat = false;
static bool g_boost = false;  // lagi ngebut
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

// NOS di dua kaki, looped = gak berhenti sampe armor dimatiin
static void nos(int me) {
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    const int tulang[4] = { 14201, 52301, 18905, 57005 };  // kaki kiri, kanan, tangan kiri, kanan
    ekor(me);  // asap tipis di kaki
    for (int i = 0; i < 4; i++) {
        if (g_api[i] && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_api[i])) & 0xff)) {
            native("SET_PARTICLE_FX_LOOPED_EVOLUTION", A(g_api[i]), S("throttle"), F(1.0f), A(0));
            // api gede pas ngebut
            native("SET_PARTICLE_FX_LOOPED_SCALE", A(g_api[i]), F(i < 2 ? (g_boost ? 0.45f : 0.25f) : (g_boost ? 0.2f : 0.12f)));
            continue;
        }
        native("USE_PARTICLE_FX_ASSET", S("core"));
        g_api[i] = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S("ent_sht_flame"), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(90.0f), F(0.0f),
                          A(native("GET_PED_BONE_INDEX", A(me), A(tulang[i]))), F(i < 2 ? (g_boost ? 0.45f : 0.25f) : (g_boost ? 0.2f : 0.12f)), A(0), A(0), A(0));  // ukuran NOS (kaki : tangan)
    }
}

// Pose terbang, nama animasi sama kayak SuitOperator.cs
enum Gaya { DIAM, NAIK, MAJU, NGEBUT, MUNDUR, TURUN };
struct Lapis { const char* dict; const char* klip; };
static const Lapis BADAN[] = {  // seluruh badan (flag 1)
    { "skydive@parachute@", "chute_idle" },
    { "amb@world_human_yoga@male@base", "base" },
    { "skydive@parachute@first_person", "chute_idle_alt_lookleft" },
    { "missfam5_yoga", "c5_pose" },
    { "skydive@parachute@", "chute_landing" },
    { "missfam5_yoga", "c5_pose" },
};
static const Lapis TANGAN[] = {  // badan atas (flag 49)
    { "move_m@wading", "idle_intro" },
    { "amb@world_human_seat_steps@female@hands_by_sides@idle_b", "idle_d" },
    { "move_m@wading", "idle_intro" },
    { "swimming@scuba", "dive_glide" },
    { "anim@mp_player_intuppersurrender", "idle_a_fp" },
    { "missfra1mcs_2_crew_react", "handsup_standing_base" },
};
static int g_gaya = -1;
static bool g_nembak = false;  // tangan lagi dipake nembak

static void main_lapis(int me, const Lapis& l, int flag) {
    if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(l.dict), S(l.klip), A(3)) & 0xff))
        native("TASK_PLAY_ANIM", A(me), S(l.dict), S(l.klip), F(3.0f), F(-3.0f), A(-1), A(flag), F(0.0f), A(0), A(0), A(0));
}

static void pose(int me, int gaya) {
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

static void matiApi() {
    for (int& h : g_api) { if (h) native("STOP_PARTICLE_FX_LOOPED", A(h), A(0)); h = 0; }
    for (int& h : g_ekor) { if (h) native("STOP_PARTICLE_FX_LOOPED", A(h), A(0)); h = 0; }
}

static void matikan(int me) {
    g_on = false;
    g_mendarat = false;
    g_boost = false;
    native("ANIMPOSTFX_STOP", S("RaceTurbo"));  // jangan sampe blur nyangkut
    native("SET_PED_CAN_RAGDOLL", A(me), A(1));
    matiApi();
    if (g_pose) native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
    g_pose = false;
    g_gaya = -1;
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(1));
    native("GIVE_WEAPON_TO_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))), A(1), A(0), A(0));
}

// ===== Kekuatan: animasi diambil dari MK47.ini =====
struct Senjata { const char* nama; const char* dict; const char* klip; const char* peluru; int jeda, damage, tulang[2]; };
static const Senjata SENJATA[] = {
    { "Repulsor", "anim@mp_player_intincarsurrenderstd@ps@", "idle_a_fp", "WEAPON_RAYPISTOL", 250, 200, { 18905, 57005 } },
    { "Uni Beam", "timetable@tracy@ig_9_11@", "base_jimmy", "WEAPON_RAILGUN", 120, 300, { 24818, 0 } },
    { "Missile", "missexile2switch", "ig_4_switch_trev_to_franklin_loop_fra", "WEAPON_RPG", 600, 200, { 45509, 40269 } },
};
static int g_pilih = 0, g_tembak = 0, g_tangan = 0;
static const Senjata* g_anim = nullptr;  // animasi nembak yang lagi jalan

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

static void stopTembak(int me) {
    if (g_anim) native("STOP_ANIM_TASK", A(me), S(g_anim->dict), S(g_anim->klip), F(3.0f));
    g_anim = nullptr;
}

// Sinar repulsor: digambar tiap frame selama g_sinar belum lewat
static int g_sinar = 0, g_sinarTulang = 0;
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
    // inti putih + pinggiran biru biar keliatan tebel
    for (int i = -2; i <= 2; i++) {
        float g = i * 0.012f;
        int merah = i == 0 ? 255 : 90;
        native("DRAW_LINE", F(a[0]), F(a[1]), F(a[2] + g), F(g_ujung[0]), F(g_ujung[1]), F(g_ujung[2] + g), A(merah), A(220), A(255), A(230));
        native("DRAW_LINE", F(a[0] + g), F(a[1]), F(a[2]), F(g_ujung[0] + g), F(g_ujung[1]), F(g_ujung[2]), A(merah), A(220), A(255), A(230));
    }
    native("DRAW_LIGHT_WITH_RANGE", F(a[0]), F(a[1]), F(a[2]), A(90), A(200), A(255), F(4.0f), F(6.0f));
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
            if (j > 0.1f && j < 3.5f) {
                native("SET_PED_TO_RAGDOLL", A(g_sasaran), A(2000), A(2000), A(0), A(0), A(0), A(0));
                native("APPLY_FORCE_TO_ENTITY", A(g_sasaran), A(1), F(dx / j * 30.0f), F(dy / j * 30.0f), F(10.0f),
                       F(0.0f), F(0.0f), F(0.0f), A(0), A(0), A(1), A(1), A(0), A(1));
                native("APPLY_DAMAGE_TO_PED", A(g_sasaran), A(60), A(1), A(0));
                native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.15f));
            }
        }
        g_sasaran = cariOrang(me, 10.0f, g_sasaran);
    }

    if (!tahan && !g_kenaPada) g_sasaran = 0;
    int ped = g_sasaran ? g_sasaran : cariOrang(me, 3.0f, 0);
    if (!ped || !posisi(me, a) || !posisi(ped, b)) return false;
    if (!tahan) return g_kenaPada != 0;

    float dx = b[0] - a[0], dy = b[1] - a[1], j = sqrtf(dx * dx + dy * dy);
    if (g_kenaPada || j < 0.1f) return true;
    g_sasaran = ped;
    native("SET_ENTITY_HEADING", A(me), F(atan2f(-dx, dy) / 0.0174533f));
    if (j > 1.8f) {  // nyamperin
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

// Tahan tombol serang = nembak, tombol bidik = ganti senjata
static void kekuatan(int me, int now) {
    sinar(me, now);
    for (int c : {24, 25, 26, 140, 141, 142, 257}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(25)) & 0xff) {
        stopTembak(me);
        g_pilih = (g_pilih + 1) % 3;
        suara("SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET");
        native("BEGIN_TEXT_COMMAND_THEFEED_POST", S("STRING"));
        native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(SENJATA[g_pilih].nama));
        native("END_TEXT_COMMAND_THEFEED_POST_TICKER", A(0), A(0));
    }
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

    if (g_pilih == 0) {
        g_sinar = now + 120;
        g_sinarTulang = tulang;
        memcpy(g_ujung, tujuan, sizeof(g_ujung));  // sinar berhenti di target
        ptfx("exp_grd_plane_post", tujuan, 1.0f);
        ptfx("ent_brk_sparking_wires", asal, 0.6f);
    }
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_on = g_suit = false;
    g_berubah = g_lepas = 0;
    g_anim = nullptr;
    g_sasaran = g_kenaPada = g_jedaTinju = g_apiTinju = 0;
    g_pilih = g_tembak = g_sinar = 0;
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
            native("RESET_PED_MOVEMENT_CLIPSET", A(me), F(0.25f));
        }
    }
    if (g_suit && (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(22)) & 0xff)) {
        if (g_ketuk && now - g_ketuk < 600) {
            g_ketuk = 0;
            if (g_on) g_mendarat = true;  // turun dulu, baru mati
            else if (!g_lepas) { mainkan(me, JONGKOK, "base", 600); g_lepas = now + 600; }  // ancang-ancang
        } else g_ketuk = now;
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
        native("SET_ENTITY_INVINCIBLE", A(me), A(1));
        native("SET_EXPLOSIVE_AMMO_THIS_FRAME", A(pl));
        native("SET_EXPLOSIVE_MELEE_THIS_FRAME", A(pl));
        // gaya jalan armor, dari paket EndGame
        native("REQUEST_ANIM_SET", S("move_m@muscle@a"));
        if (native("HAS_ANIM_SET_LOADED", S("move_m@muscle@a")) & 0xff)
            native("SET_PED_MOVEMENT_CLIPSET", A(me), S("move_m@muscle@a"), F(0.25f));
        if (!g_berubah && !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) kekuatan(me, now);
    } else stopTembak(me);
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
        suara("MP_Flash", "WastedSounds");
    }
    if (blurSelesai && now >= blurSelesai) {
        blurSelesai = 0;
        native("ANIMPOSTFX_STOP", S("RaceTurbo"));
    }
    // ambang masuk 0.5, keluar 0.25, biar pose gak kedip-kedip
    static bool ngebut = false;
    float dorong = -analog(31);
    ngebut = ngebut ? dorong > 0.25f : dorong > 0.5f;
    native("SET_PED_CAN_RAGDOLL", A(me), A(0));  // biar animasi gak keputus
    int gaya = DIAM;
    if (g_mendarat) gaya = TURUN;
    else if (ngebut) gaya = g_boost ? NGEBUT : MAJU;
    else if (dorong < -0.25f) gaya = MUNDUR;
    else if (analog(22) > 0.5f) gaya = NAIK;
    g_nembak = g_anim != nullptr;
    pose(me, gaya);

    // Mendarat: abis lompat 2x, atau tahan lari pas udah deket tanah
    const uint64_t siapa[] = { A(me) };
    uint64_t hasil[8] = {0};
    float tinggi = 100.0f;
    if (g_call("GET_ENTITY_HEIGHT_ABOVE_GROUND", siapa, 1, hasil)) memcpy(&tinggi, &hasil[0], 4);
    // api nyala cuma pas di udara, atau lagi mau lepas landas
    if (tinggi > 1.5f || analog(22) > 0.5f) nos(me);
    else matiApi();
    if (tinggi < 2.0f && (g_mendarat || analog(21) > 0.5f)) {
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
        matikan(me);
        hantam(me);
        suara("ScreenFlash", "MissionFailedSounds");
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

    float maju = -analog(31) * (g_boost ? 60.0f : 30.0f);
    float naik = (analog(22) - analog(21)) * 15.0f;  // tahan lompat = naik, lari = turun
    const float mau[3] = { -sinf(yaw) * cosf(pitch) * maju, cosf(yaw) * cosf(pitch) * maju, sinf(pitch) * maju + naik };
    static float v[3] = {0, 0, 0};
    static int terakhir = 0;
    if (now - terakhir > 200) v[0] = v[1] = v[2] = 0;  // baru mulai terbang
    terakhir = now;
    for (int i = 0; i < 3; i++) v[i] += (mau[i] - v[i]) * 0.08f;  // makin kecil makin licin
    native("SET_ENTITY_VELOCITY", A(me), F(v[0]), F(v[1]), F(v[2]));

    // Diem = tegak. Ngebut = badan rebah, kepala di depan (ikut naik/nukik kamera)
    static float miring = 0;
    float laju = maju / 30.0f;
    static float guling = 0;  // badan ikut miring pas belok
    guling += ((g_boost ? analog(30) * 25.0f : 0.0f) - guling) * 0.08f;
    // dive_glide udah posisi rebah, jadi cukup ikut miring kamera
    float target = g_boost ? pitch / 0.0174533f : laju * -12.0f;  // pelan: condong dikit
    miring += (target - miring) * 0.12f;  // pelan-pelan biar halus
    native("SET_ENTITY_ROTATION", A(me), F(miring), F(guling), F(yaw / 0.0174533f), A(2), A(1));
}

EXPORT void luvhub_plugin_unload() {
    if (g_call) {
        int me = native("PLAYER_PED_ID");
        stopTembak(me);
        padamTinju();
        if (g_on) matikan(me);
        if (g_suit) {
            native("SET_ENTITY_INVINCIBLE", A(me), A(0));
            native("RESET_PED_MOVEMENT_CLIPSET", A(me), F(0.25f));
        }
    }
    g_call = nullptr;
}
