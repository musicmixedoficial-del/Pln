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

// Tombol sama kayak Iron Man
static const int T_UBAH = 27;   // HP: tahan 3 detik = transform / balik
static const int T_GANTI = 25;  // bidik: ganti jurus
static const int T_PAKAI = 24;  // serang: pakai jurus
static const int T_ANGKAT = 23; // masuk kendaraan: angkat / lempar

static const char* TINJU = "melee@unarmed@streamed_core";
static const char* TEPUK = "anim@mp_player_intcelebrationmale@slow_clap";
static const char* RAUNG = "rcmfanatic1celebrate";
static const char* ANGKAT = "anim@mp_player_intuppersurrender";

enum { GEMPA, PETIR, TINJUBERAT, BANTING, LOMPAT, PUTAR, CABUT, REMUK, JUMLAH };
static const char* NAMA[JUMLAH] = { "GEMPA BERUNTUN", "TEPUK PETIR", "TINJU BERAT", "BANTING MUSUH", "LOMPAT ROKET", "PUSARAN BAJA", "CABUT KEPALA", "REMUK TOTAL" };

static int g_korban = 0, g_gempa = 0, g_putar = 0;
static int g_tahan = 0, g_udaraSejak = 0;
static bool g_kunci = false;  // HP harus dilepas dulu sebelum transform lagi
static bool g_hulk = false, g_mauUbah = false, g_diUdara = false;
static int g_modelAsli = 0, g_batasUbah = 0, g_jurus = 0, g_mobil = 0;
static int g_aksi = -1, g_waktuAksi = 0;  // ledakan yang nunggu animasi

static bool ya(const char* n, int a) { return native(n, A(a)) & 0xff; }
static bool ditekan(int t) { return native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(t)) & 0xff; }

static bool vektor(const char* nama, const uint64_t* in, int n, float* v) {
    uint64_t out[8] = {0};
    if (!g_call(nama, in, n, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&v[i], &out[i], 4);
    return true;
}

// ===== Terbang (dari plugin Iron Man) =====
static bool g_on = false;
static int g_ketuk = 0;
static int g_api[12] = {0};  // tiga lapis api per titik, gantian
static int g_ekor[4] = {0, 0, 0, 0};  // semburan + jejak di kaki
static bool g_pose = false, g_mendarat = false;
static float g_sisaTurun = 0;  // meter yang masih harus diturunin
static int g_sampai = 0;
static bool g_turun = false;  // klik lari = turun, klik lagi = rem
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
            native("SET_PARTICLE_FX_LOOPED_SCALE", A(g_api[j]), F(i < 2 ? (g_boost ? 0.45f : 0.25f) : (g_boost ? 0.2f : 0.12f)));
            continue;
        }
        native("USE_PARTICLE_FX_ASSET", S("veh_xs_vehicle_mods"));
        g_api[j] = native("START_PARTICLE_FX_LOOPED_ON_ENTITY_BONE", S("veh_nitrous"), A(me), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(90.0f), F(0.0f),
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

// Animasi bawaan game: berubah (pamer otot) dan jongkok ala superhero
static const char* BERUBAH = "anim@mp_player_intupperkarate_chops";  // dari MK47.ini
static const char* JONGKOK = "amb@medic@standing@kneel@base";
static const char* BANGUN = "get_up@directional@movement@from_knees@action";
static int g_lepas = 0;  // waktu selesai animasi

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
    g_boost = false;
    g_turun = false;
    g_sampai = 0;
    native("ANIMPOSTFX_STOP", S("RaceTurbo"));  // jangan sampe blur nyangkut
    native("SET_PED_CAN_RAGDOLL", A(me), A(1));
    matiApi();
    if (g_pose) native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
    g_pose = false;
    g_gaya = -1;
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(1));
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
static float angka(const char* nama, int ent) {
    const uint64_t in[] = { A(ent) };
    uint64_t out[8] = {0};
    float v = 0;
    if (g_call(nama, in, 1, out)) memcpy(&v, &out[0], 4);
    return v;
}

static int g_sibuk = 0, g_dash = 0;  // lagi animasi jurus / lagi melesat
static bool g_lompat = false;        // lagi LOMPAT HULK, jangan auto terbang

static void ptfx(const char* nama, const float* p, float skala) {
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    native("USE_PARTICLE_FX_ASSET", S("core"));
    native("START_PARTICLE_FX_NON_LOOPED_AT_COORD", S(nama), F(p[0]), F(p[1]), F(p[2]), F(0.0f), F(0.0f), F(0.0f), F(skala), A(0), A(0), A(0));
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

static void mainkan(int me, const char* dict, const char* nama, int lama);

static void terbang(int me, int now) {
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
    ngebut = ngebut ? dorong > 0.25f : dorong > 0.5f;
    native("SET_PED_CAN_RAGDOLL", A(me), A(0));  // biar animasi gak keputus
    int gaya = DIAM;
    if (g_mendarat) gaya = TURUN;
    else if (ngebut) gaya = g_boost ? NGEBUT : MAJU;
    else if (dorong < -0.25f) gaya = MUNDUR;
    else if (analog(22) > 0.5f) gaya = NAIK;
    g_nembak = g_mobil != 0;
    if (now >= g_sibuk) pose(me, gaya);  // sama kayak Iron Man, kecuali pas animasi jurus
    else g_gaya = -1;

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

    if (tinggi < 2.0f && g_mendarat) {
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
        matikan(me);
        hantam(me);
        suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
        mainkan(me, BANGUN, "getup_r_0", 1200);  // mendarat terus bangkit
        g_diUdara = false;  // jangan ledakan dobel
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
    // Turun pake hitungan ketinggian, bukan jatuh: lepas tombol = berhenti di situ
    static float tujuanZ = 0;
    static int jamTurun = 0;
    static bool lagiTurun = false;
    float kini[3];
    if (posisi(me, kini)) {
        if (g_turun) {
            if (!lagiTurun || now - jamTurun > 200) { tujuanZ = kini[2]; jamTurun = now; }
            float dt = (now - jamTurun) / 1000.0f;
            if (dt > 0.05f) dt = 0.05f;
            tujuanZ -= (g_boost ? 25.0f : 10.0f) * dt;  // meter per detik
            if (tujuanZ < kini[2] - 3.0f) tujuanZ = kini[2] - 3.0f;  // jangan ninggalin badan
            v[2] = (tujuanZ - kini[2]) * 8.0f;
            jamTurun = now;
        } else if (lagiTurun) v[2] = 0;  // rem langsung
        lagiTurun = g_turun;
    }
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
    if (now >= g_dash) native("SET_ENTITY_VELOCITY", A(me), F(v[0]), F(v[1]), F(v[2]));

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

static void main_anim(int me, const char* dict, const char* nama, int lama, int flag) {
    if (native("HAS_ANIM_DICT_LOADED", S(dict)) & 0xff)
        native("TASK_PLAY_ANIM", A(me), S(dict), S(nama), F(8.0f), F(-4.0f), A(lama), A(flag), F(0.0f), A(0), A(0), A(0));
}

// ledakan di posisi relatif badan (x = samping, y = depan)
static void boom(int me, float x, float y) {
    float p[3];
    const uint64_t in[] = { A(me), F(x), F(y), F(-0.8f) };
    if (!vektor("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4, p)) return;
    native("ADD_EXPLOSION", F(p[0]), F(p[1]), F(p[2]), A(7), F(1.0f), A(1), A(0), F(1.0f));
}

static void dorong(int me, float maju, float naik) {
    float f[3];
    const uint64_t in[] = { A(me) };
    if (vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f))
        native("SET_ENTITY_VELOCITY", A(me), F(f[0] * maju), F(f[1] * maju), F(naik));
}

static void lepasMobil(int me, float kuat) {
    if (!g_mobil) return;
    if (ya("DOES_ENTITY_EXIST", g_mobil)) {
        native("DETACH_ENTITY", A(g_mobil), A(1), A(1));
        float f[3];
        const uint64_t in[] = { A(me) };
        if (kuat > 0 && vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f))
            native("SET_ENTITY_VELOCITY", A(g_mobil), F(f[0] * kuat), F(f[1] * kuat), F(8.0f));
    }
    native("STOP_ANIM_TASK", A(me), S(ANGKAT), S("idle_a_fp"), F(3.0f));
    g_mobil = 0;
}

static void angkat(int me) {
    if (g_mobil) { lepasMobil(me, 45.0f); return; }
    float a[3];
    const uint64_t in[] = { A(me), A(1) };
    if (!vektor("GET_ENTITY_COORDS", in, 2, a)) return;
    int m = native("GET_CLOSEST_VEHICLE", F(a[0]), F(a[1]), F(a[2]), F(7.0f), A(0), A(127));
    if (!m) return;
    g_mobil = m;
    native("ATTACH_ENTITY_TO_ENTITY", A(m), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(0))),
           F(0.0f), F(0.0f), F(2.2f), F(0.0f), F(0.0f), F(90.0f), A(0), A(0), A(0), A(0), A(2), A(1));
}

// ===== LOMPAT ROKET: jongkok -> meluncur -> diem di langit -> nukik -> hantam =====
static int g_roket = 0, g_roketSejak = 0;  // 0 = gak aktif

static void tahap(int t, int now) { g_roket = t; g_roketSejak = now; }

static void roket(int me, int now) {
    const int lama = now - g_roketSejak;
    const float hadap = angka("GET_ENTITY_HEADING", me), r = hadap * 0.0174533f;
    native("DISABLE_CONTROL_ACTION", A(0), A(21), A(1));
    native("DISABLE_CONTROL_ACTION", A(0), A(22), A(1));
    if (g_roket == 1) {  // ancang-ancang
        if (lama < 500) return;
        native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
        native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.3f));
        suara("Hit", "RESPAWN_ONLINE_SOUNDSET");
        tahap(2, now);
        return;
    }
    native("SET_ENTITY_HAS_GRAVITY", A(me), A(0));
    g_nembak = false;
    g_boost = g_roket != 3;  // api gede pas meluncur & nukik
    nos(me);
    if (g_roket == 2) {  // naik
        pose(me, NAIK);
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(45.0f));
        if (lama > 900) tahap(3, now);
    } else if (g_roket == 3) {  // diem di langit
        pose(me, DIAM);
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
        if (lama > 500) tahap(4, now);
    } else {  // nukik
        pose(me, NGEBUT);
        native("SET_ENTITY_ROTATION", A(me), F(-35.0f), F(0.0f), F(hadap), A(2), A(1));
        native("SET_ENTITY_VELOCITY", A(me), F(-sinf(r) * 25.0f), F(cosf(r) * 25.0f), F(-45.0f));
        const bool sampai = angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", me) < 3.0f || (lama > 300 && !ya("IS_ENTITY_IN_AIR", me));
        if (!sampai && lama < 5000) return;
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(0.0f));
        native("SET_ENTITY_ROTATION", A(me), F(0.0f), F(0.0f), F(hadap), A(2), A(1));
        matikan(me);
        g_roket = 0;
        g_diUdara = false;
        hantam(me);
        boom(me, 4.0f, 0.0f); boom(me, -4.0f, 0.0f); boom(me, 0.0f, 4.0f); boom(me, 0.0f, -4.0f);
        mainkan(me, JONGKOK, "base", 700);
    }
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

// animasi dari mod HULK (kalau udah dipasang di game), kalau gak ada pake bawaan
static const char* A_TEPUK = "export@nib@hulk@thunderclap";
static const char* A_TINJU = "export@nib@hulk@heavy_punch_left";

static void animMod(int me, const char* dict, const char* klip, const char* dict2, const char* klip2, int lama) {
    if (native("HAS_ANIM_DICT_LOADED", S(dict)) & 0xff) main_anim(me, dict, klip, lama, 0);
    else main_anim(me, dict2, klip2, lama, 0);
}

static void pakai(int me, int now) {
    int jeda = 400;
    if (g_jurus == LOMPAT) { if (g_on) matikan(me); mainkan(me, JONGKOK, "base", 600); tahap(1, now); return; }
    if (g_jurus == GEMPA) { main_anim(me, TINJU, "ground_attack_on_spot", 1300, 0); g_gempa = 0; }
    else if (g_jurus == PETIR) { animMod(me, A_TEPUK, "nib@super@thunderclap", TEPUK, "slow_clap", 1200); jeda = 600; }
    else if (g_jurus == TINJUBERAT) { animMod(me, A_TINJU, "nib@thor@heavy_punch_left", TINJU, "heavy_punch_a", 900); dorong(me, 12.0f, 0.0f); }
    else if (g_jurus == BANTING || g_jurus == CABUT || g_jurus == REMUK) {
        g_gempa = 0;
        g_korban = cariOrang(me, 5.0f, 0);
        if (!g_korban) return;
        native("ATTACH_ENTITY_TO_ENTITY", A(g_korban), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(57005))),
               F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(0.0f), A(0), A(0), A(0), A(1), A(2), A(1));
        main_anim(me, TINJU, "ground_attack_on_spot", 1200, 0);
        jeda = 650;
    } else { g_putar = now + 1500; return; }  // PUSARAN BAJA
    g_aksi = g_jurus;
    g_waktuAksi = now + jeda;
}

// korban dilepas: dibanting ke tanah
static void banting() {
    if (g_korban && ya("DOES_ENTITY_EXIST", g_korban)) {
        native("DETACH_ENTITY", A(g_korban), A(1), A(1));
        native("SET_PED_TO_RAGDOLL", A(g_korban), A(3000), A(3000), A(0), A(0), A(0), A(0));
        native("SET_ENTITY_VELOCITY", A(g_korban), F(0.0f), F(0.0f), F(-30.0f));
        native("APPLY_DAMAGE_TO_PED", A(g_korban), A(200), A(1), A(0));
    }
    g_korban = 0;
}

// balikin efek hulk (dipakai pas balik normal & unload)
static void normal(int me) {
    banting();
    if (g_on || g_roket) matikan(me);
    g_roket = 0;
    lepasMobil(me, 0.0f);
    g_hulk = g_lompat = false;
    g_lepas = g_ketuk = 0;
    native("DISABLE_PED_PAIN_AUDIO", A(me), A(0));
    native("GIVE_WEAPON_TO_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))), A(1), A(0), A(0));
    g_aksi = -1;
    native("SET_PLAYER_INVINCIBLE", A(native("PLAYER_ID")), A(0));
    native("SET_ENTITY_INVINCIBLE", A(me), A(0));
    native("SET_PED_CAN_RAGDOLL", A(me), A(1));
    native("RESET_PED_MOVEMENT_CLIPSET", A(me), F(0.25f));
    native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(native("PLAYER_ID")), F(1.0f));
}

static void tulis(const char* t);

// ganti model, dicoba tiap frame sampai modelnya kebaca
static void ubah(int now) {
    int me = native("PLAYER_PED_ID");
    int hash = g_hulk ? g_modelAsli : native("GET_HASH_KEY", S("HulkbusterIW"));
    if (now > g_batasUbah || !ya("IS_MODEL_IN_CDIMAGE", hash)) { g_mauUbah = false; return; }
    native("REQUEST_MODEL", A(hash));
    if (!ya("HAS_MODEL_LOADED", hash)) return;
    g_mauUbah = false;
    if (g_hulk) normal(me);
    else { g_modelAsli = native("GET_ENTITY_MODEL", A(me)); g_hulk = true; g_diUdara = false; }
    native("SET_PLAYER_MODEL", A(native("PLAYER_ID")), A(hash));
    native("SET_PED_DEFAULT_COMPONENT_VARIATION", A(native("PLAYER_PED_ID")));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(hash));
}

static void tulis(const char* t) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(0.5f), F(0.5f));
    native("SET_TEXT_COLOUR", A(255), A(190), A(40), A(230));
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(t));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(0.42f), F(0.92f), A(0));
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_hulk = g_mauUbah = false;
    g_jurus = g_mobil = 0;
    g_on = g_lompat = g_diUdara = false;
    g_tahan = g_korban = g_gempa = g_putar = g_udaraSejak = g_lepas = g_ketuk = g_sibuk = g_dash = 0;
    g_kunci = false;
    g_roket = 0;
    g_aksi = -1;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    native("DISABLE_CONTROL_ACTION", A(0), A(T_UBAH), A(1));
    native("REQUEST_ANIM_DICT", S(JONGKOK));
    native("REQUEST_ANIM_DICT", S(BANGUN));
    bool pencet = native("IS_DISABLED_CONTROL_PRESSED", A(0), A(T_UBAH)) & 0xff;
    if (!pencet) { g_tahan = 0; g_kunci = false; }
    else if (!g_kunci && !g_mauUbah) {
        if (!g_tahan) g_tahan = now;
        int lama = now - g_tahan;
        if (lama > 300) {  // ketuk biasa gak ngapa-ngapain
            char teks[48];
            snprintf(teks, sizeof(teks), "%s %d%%", g_hulk ? "LEPAS HULKBUSTER" : "HULKBUSTER", lama >= 3000 ? 100 : lama / 30);
            tulis(teks);
        }
        if (lama >= 3000) {
            g_tahan = 0;
            g_kunci = true;
            int p = native("PLAYER_PED_ID");
            if (g_on) matikan(p);
            mainkan(p, JONGKOK, "base", 800);
            g_mauUbah = true;
            g_batasUbah = now + 5000;
            suara("FocusIn", "HintCamSounds");
        }
    }
    if (g_mauUbah) {
        bool sebelum = g_hulk;
        ubah(now);
        if (sebelum != g_hulk) {  // beneran ganti
            native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.4f));
            native("ANIMPOSTFX_PLAY", S("SuccessMichael"), A(1000), A(0));
            suara("Hit_1", "LONG_PLAYER_SWITCH_SOUNDS");
        }
    }
    if (!g_hulk) return;

    int me = native("PLAYER_PED_ID"), pl = native("PLAYER_ID");
    for (const char* d : { TINJU, TEPUK, ANGKAT }) native("REQUEST_ANIM_DICT", S(d));
    for (const char* d : { A_TEPUK, A_TINJU })
        if (native("DOES_ANIM_DICT_EXIST", S(d)) & 0xff) native("REQUEST_ANIM_DICT", S(d));
    native("SET_PLAYER_INVINCIBLE", A(pl), A(1));
    native("SET_ENTITY_INVINCIBLE", A(me), A(1));
    native("SET_PED_CAN_RAGDOLL", A(me), A(0));
    native("SET_SUPER_JUMP_THIS_FRAME", A(pl));
    native("SET_EXPLOSIVE_MELEE_THIS_FRAME", A(pl));
    native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(pl), F(1.49f));
    // lari = langkah lebar, tangan ngayun, tiap injakan berat
    const bool lari = !g_on && !g_roket && !ya("IS_ENTITY_IN_AIR", me) && (ya("IS_PED_RUNNING", me) || ya("IS_PED_SPRINTING", me) ||
        ((native("IS_CONTROL_PRESSED", A(0), A(21)) & 0xff) && fabsf(analog(30)) + fabsf(analog(31)) > 0.5f));
    // berdiri & jalan = gaya armor balistik (kaki ngangkang, tangan ngebuka), cadangannya gaya berotot
    native("REQUEST_ANIM_SET", S("anim_group_move_ballistic"));
    native("REQUEST_ANIM_SET", S("move_m@muscle@a"));
    const char* gayaBadan = (native("HAS_ANIM_SET_LOADED", S("anim_group_move_ballistic")) & 0xff) ? "anim_group_move_ballistic" : "move_m@muscle@a";
    if (lari) {
        native("RESET_PED_MOVEMENT_CLIPSET", A(me), F(0.25f));
        native("SET_PED_MOVE_RATE_OVERRIDE", A(me), F(0.9f));  // agak lambat biar kerasa berat
        static int injak = 0;
        float kaki[3];
        if (now - injak > 330 && posisi(me, kaki)) {
            injak = now;
            kaki[2] -= 1.0f;
            ptfx("ent_amb_stoner_landing", kaki, 1.2f);
            native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.08f));
        }
    } else if (native("HAS_ANIM_SET_LOADED", S(gayaBadan)) & 0xff)
        native("SET_PED_MOVEMENT_CLIPSET", A(me), S(gayaBadan), F(0.25f));

    if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) {
        lepasMobil(me, 0.0f);
        if (g_roket) { matikan(me); g_roket = 0; }
        g_diUdara = false;
        g_aksi = -1;
        return;
    }
    for (int c : { 24, 25, 26, 140, 141, 142, 257 }) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    // tombol kendaraan cuma diambil alih kalau megang / deket mobil
    float aku[3];
    if (g_mobil || (posisi(me, aku) && native("GET_CLOSEST_VEHICLE", F(aku[0]), F(aku[1]), F(aku[2]), F(7.0f), A(0), A(127))))
        native("DISABLE_CONTROL_ACTION", A(0), A(T_ANGKAT), A(1));

    if (g_roket) { roket(me, now); return; }

    // lompat 2x cepat = terbang / mendarat
    if (ditekan(22)) {
        if (g_ketuk && now - g_ketuk < 600) {
            g_ketuk = 0;
            if (g_on) g_mendarat = true;
            else if (!g_lepas) { mainkan(me, JONGKOK, "base", 600); g_lepas = now + 600; }
        } else g_ketuk = now;
    }
    if (g_ketuk && now - g_ketuk >= 600) g_ketuk = 0;
    if (g_lepas && now >= g_lepas) {
        g_lepas = 0;
        g_on = true;
        g_mendarat = false;
        suara("Hit", "RESPAWN_ONLINE_SOUNDSET");
        native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(15.0f));
    }
    // jatuh dari tinggi = langsung melayang
    if (!g_on && !g_lepas && !g_lompat && ya("IS_PED_FALLING", me) && angka("GET_ENTITY_HEIGHT_ABOVE_GROUND", me) > 3.0f) {
        native("CLEAR_PED_TASKS_IMMEDIATELY", A(me));
        g_on = true;
        g_mendarat = false;
    }
    native("DISABLE_PED_PAIN_AUDIO", A(me), A(1));
    native("REMOVE_WEAPON_FROM_PED", A(me), A(native("GET_HASH_KEY", S("GADGET_PARACHUTE"))));

    if (g_mobil && !ya("DOES_ENTITY_EXIST", g_mobil)) g_mobil = 0;
    if (ditekan(T_ANGKAT)) angkat(me);
    if (g_mobil) {
        if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(ANGKAT), S("idle_a_fp"), A(3)) & 0xff))
            main_anim(me, ANGKAT, "idle_a_fp", -1, 49);
        if (ditekan(T_PAKAI)) lepasMobil(me, 45.0f);
    } else {
        if (ditekan(T_GANTI)) {
            g_jurus = (g_jurus + 1) % JUMLAH;
            suara("SELECT", "HUD_FRONTEND_DEFAULT_SOUNDSET");
            native("BEGIN_TEXT_COMMAND_THEFEED_POST", S("STRING"));
            native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(NAMA[g_jurus]));
            native("END_TEXT_COMMAND_THEFEED_POST_TICKER", A(0), A(0));
        }
        if (ditekan(T_PAKAI) && g_aksi < 0 && !g_putar) {
            pakai(me, now);
            g_sibuk = now + 900;
            
        }
    }

    // mendarat = otomatis hantam
    bool udara = ya("IS_ENTITY_IN_AIR", me);
    if (udara && !g_diUdara) g_udaraSejak = now;
    if (g_diUdara && !udara && !g_on && (g_lompat || now - g_udaraSejak > 900)) { main_anim(me, TINJU, "ground_attack_on_spot", 900, 0); boom(me, 0.0f, 1.5f); }
    g_diUdara = udara;
    if (!udara && now >= g_dash) g_lompat = false;

    if (g_aksi >= 0 && now >= g_waktuAksi) {
        if (g_aksi == GEMPA) boom(me, 0.0f, 3.0f + g_gempa * 4.0f);
        else if (g_aksi == PETIR) { boom(me, 0.0f, 4.0f); boom(me, -3.0f, 7.0f); boom(me, 3.0f, 7.0f); boom(me, 0.0f, 10.0f); }
        else if (g_aksi == TINJUBERAT) boom(me, 0.0f, 2.5f);
        else if (g_aksi == CABUT) {
            if (g_korban && ya("DOES_ENTITY_EXIST", g_korban))
                native("EXPLODE_PED_HEAD", A(g_korban), A(native("GET_HASH_KEY", S("WEAPON_PISTOL"))));
            banting();
        }
        else if (g_aksi == REMUK) {
            float k[3];
            if (g_korban && ya("DOES_ENTITY_EXIST", g_korban) && g_gempa < 3) {  // dibanting bolak-balik
                native("ATTACH_ENTITY_TO_ENTITY", A(g_korban), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(0))),
                       F(0.0f), F(1.6f), F(g_gempa % 2 ? 1.2f : -0.6f), F(g_gempa % 2 ? 0.0f : 90.0f), F(0.0f), F(0.0f), A(0), A(0), A(0), A(0), A(2), A(1));
                native("APPLY_PED_DAMAGE_PACK", A(g_korban), S("BigHitByVehicle"), F(0.0f), F(1.0f));
                if (posisi(g_korban, k)) ptfx("ent_amb_stoner_landing", k, 2.0f);
                main_anim(me, TINJU, "ground_attack_on_spot", 400, 0);
            } else banting();
        }
        else if (g_aksi == BANTING) { banting(); boom(me, 0.0f, 3.0f); }
        native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.6f));
        if (g_aksi == GEMPA && ++g_gempa < 4) g_waktuAksi = now + 220;  // ledakan jalan maju
        else if (g_aksi == REMUK && g_korban && ++g_gempa <= 3) g_waktuAksi = now + 350;
        else g_aksi = -1;
    }
    // muter sambil nyapu semua orang di sekitar
    if (g_putar) {
        if (now >= g_putar) { g_putar = 0; boom(me, 0.0f, 3.0f); }
        else {
            native("SET_ENTITY_HEADING", A(me), F(fmodf(angka("GET_ENTITY_HEADING", me) + 30.0f, 360.0f)));
            if (!(native("IS_ENTITY_PLAYING_ANIM", A(me), S(TINJU), S("heavy_punch_a"), A(3)) & 0xff))
                main_anim(me, TINJU, "heavy_punch_a", -1, 49);
            const int ped = cariOrang(me, 4.5f, 0);
            float a[3], b[3];
            if (ped && posisi(me, a) && posisi(ped, b)) {
                native("SET_PED_TO_RAGDOLL", A(ped), A(3000), A(3000), A(0), A(0), A(0), A(0));
                native("SET_ENTITY_VELOCITY", A(ped), F((b[0] - a[0]) * 10.0f), F((b[1] - a[1]) * 10.0f), F(10.0f));
            }
        }
        if (!g_putar) native("STOP_ANIM_TASK", A(me), S(TINJU), S("heavy_punch_a"), F(3.0f));
    }
    if (!g_tahan) tulis(NAMA[g_jurus]);
    if (g_on) terbang(me, now);
}

EXPORT void luvhub_plugin_unload() {
    if (g_call && g_hulk) normal(native("PLAYER_PED_ID"));
    g_call = nullptr;
}
