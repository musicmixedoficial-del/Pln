// Ghost Rider: 24 jurus. Plugin berdiri sendiri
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

static bool vektor(const char* nama, const uint64_t* in, int n, float* v) {
    uint64_t out[8] = {0};
    if (!g_call(nama, in, n, out)) return false;
    for (int i = 0; i < 3; i++) memcpy(&v[i], &out[i], 4);
    return true;
}
static bool posisi(int ent, float* p) {
    const uint64_t in[] = { A(ent), A(1) };
    return vektor("GET_ENTITY_COORDS", in, 2, p);
}
static int g_kenaEnt = 0;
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
static void ptfx(const char* nama, const float* p, float skala) {
    skala *= 1.4f;  // gedein semua efek di sini
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    native("USE_PARTICLE_FX_ASSET", S("core"));
    native("START_PARTICLE_FX_NON_LOOPED_AT_COORD", S(nama), F(p[0]), F(p[1]), F(p[2]), F(0.0f), F(0.0f), F(0.0f), F(skala), A(0), A(0), A(0));
}
static void tulis(const char* t, float x, float y, float skala) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(skala), F(skala));
    native("SET_TEXT_COLOUR", A(255), A(150), A(30), A(240));
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(t));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

static float ease(float t) { if (t < 0) t = 0; if (t > 1) t = 1; return t * t * (3.0f - 2.0f * t); }
static float g_hadap = 0;
static void camKick(float kuat, const char* jenis) { native("SHAKE_GAMEPLAY_CAM", S(jenis), F(kuat)); }

static const char* JURUS[] = {"Aura Api", "Motor Neraka", "Jejak Api", "Naik Tembok", "Jalan di Air", "Cambuk Api",
    "Tarik Orang", "Tarik Mobil", "Puteran Rantai", "Ayun Rantai", "Rantai Meledak", "Tatapan Penebusan", "Napas Api",
    "Bola Api", "Tinju Api", "Hantam Tanah", "Hujan Api", "Mobil Neraka", "Amukan",
    "Mode Rantai", "Cekik Neraka", "Kendali Rantai", "Dimensi Rantai", "Meteor Neraka",
    // 10 jurus khusus pas Amukan nyala
    "Raungan Iblis", "Pilar Neraka", "Badai Rantai", "Sedot Jiwa", "Garis Kiamat", "Terjang Meteor",
    "Angkat Massal", "Banting Massal", "Bombardir", "Kiamat"};  // + Berubah = 25
static const int JUMLAH = sizeof(JURUS) / sizeof(JURUS[0]);
static const int JUMLAH_BIASA = JUMLAH - 10;
static bool g_on = false, g_aura = false, g_jejak = false, g_tembok = false, g_air = false, g_amuk = false;
static int g_pilih = 0, g_asli = 0, g_gantiSampai = 0, g_tuju = 0, g_apiKepala = 0, g_motor = 0, g_motorSampai = 0, g_jeda = 0, g_jedaApi = 0;

static int g_cast = 0, g_castJurus = 0, g_castLama = 1, g_prop = 0, g_propHapus = 0;
static void tutupTatap();
static int g_sinemaMulai = 0, g_sinemaSampai = 0;  // kamera jurus
static int g_susul = 0, g_susulMulai = 0;
static int g_kiamat = 0, g_badai = 0, g_badaiJurus = 0;  // adegan kiamat & efek rantai amukan
static float g_pusatKiamat[3], g_pusatBadai[3];
static int g_ubah = 0;  // adegan masuk mode amukan
static int g_meteor[5] = {0};  // gugusan batu biar jadi meteor raksasa
static void hapusMeteor() {
    for (int i = 0; i < 5; i++) {
        if (!g_meteor[i]) continue;
        native("SET_ENTITY_AS_MISSION_ENTITY", A(g_meteor[i]), A(1), A(1));
        native("SET_ENTITY_VISIBLE", A(g_meteor[i]), A(0), A(0));
        uint64_t h[1] = { A(g_meteor[i]) };
        native("DELETE_ENTITY", (uint64_t)(uintptr_t)h);
        g_meteor[i] = 0;
    }
}
static int modelMeteor() {  // pake model pertama yang ada di game
    for (const char* m : { "prop_asteroid_01", "prop_rock_4_big2", "prop_test_boulder_01" }) {
        int h = native("GET_HASH_KEY", S(m));
        if (native("IS_MODEL_IN_CDIMAGE", A(h)) & 0xff) return h;
    }
    return native("GET_HASH_KEY", S("prop_asteroid_01"));
}
static float g_susulKe[3], g_susulDari[3];
static bool g_modeRantai = false;
static int g_korban = 0, g_pegang = 0, g_pegangMulai = 0, g_dimensi = 0;  // g_pegang: 0 kosong, 1 cekik, 2 kendali

static void ledak(const float* p, int jenis) {
    native("ADD_EXPLOSION", F(p[0]), F(p[1]), F(p[2]), A(jenis), F(g_amuk ? 3.0f : 1.0f), A(1), A(0), F(0.4f), A(0));
}
static void api(const float* p) { native("START_SCRIPT_FIRE", F(p[0]), F(p[1]), F(p[2]), A(3), A(0)); }
// rantai() nyimpen ujungnya, gambarRantai() nyusun rantainya tiap frame
static float g_ujung[16][3];
static int g_nRantai = 0, g_rantaiSampai = 0, g_rantaiMulai = 0, g_ujungEnt[16];  // ujungEnt: korban yang kelilit

static void rantai(const float* a, const float* b) {
    (void)a;  // pangkalnya selalu tangan kanan
    int now = native("GET_GAME_TIMER");
    if (now != g_rantaiMulai) { g_nRantai = 0; g_rantaiMulai = now; g_rantaiSampai = now + 900; }
    if (g_nRantai < 16) { g_ujungEnt[g_nRantai] = 0; memcpy(g_ujung[g_nRantai++], b, sizeof(float) * 3); }
}
// ujung rantai terakhir nempel ke korban, ngikutin badannya pas ragdoll
static void ikat(int ent) {
    if (!g_nRantai || g_rantaiMulai != native("GET_GAME_TIMER")) return;
    g_ujungEnt[g_nRantai - 1] = ent;
    g_rantaiSampai = g_rantaiMulai + 2500;
}
static void garis(const float* a, const float* b);
#define JARAK_RANTAI 89.0f  // meter, jangkauan mode rantai
static void rantaiHidup(const float* a, const float* b, int now, float ombak, float lengkung, float tanah);
static float g_sisi = 1.0f;  // arah sabetan, gantian kiri kanan
static bool tulang(int ped, int id, float* p);
static void lilit(const float* pusat, float radius, float z, float naik, float putar);
static void gambarRantai(int me, int now) {
    if (now >= g_rantaiSampai) return;
    float a[3];
    const uint64_t in[] = { A(me), A(57005), F(0.0f), F(0.0f), F(0.0f) };
    if (!vektor("GET_PED_BONE_COORDS", in, 5, a)) return;
    int t = now - g_rantaiMulai, sisa = g_rantaiSampai - now;
    float maju = t < 180 ? t / 180.0f : (sisa < 300 ? sisa / 300.0f : 1.0f);
    float lendut = t < 450 ? (450 - t) / 450.0f : 0.0f;
    for (int n = 0; n < g_nRantai; n++) {
        int korban = g_ujungEnt[n];
        if (korban && (native("DOES_ENTITY_EXIST", A(korban)) & 0xff)) {
            bool orang = native("IS_ENTITY_A_PED", A(korban)) & 0xff;
            if (orang ? tulang(korban, 24818, g_ujung[n]) : posisi(korban, g_ujung[n])) {  // 24818 = dada
                if (orang && t >= 180 && sisa >= 300) {  // lilit badan
                    lilit(g_ujung[n], 0.24f, -0.12f, 0.22f, t * 0.004f);
                    float leher[3];
                    if (tulang(korban, 39317, leher)) lilit(leher, 0.15f, -0.05f, 0.1f, -t * 0.004f);
                }
            }
        }
        float ujung[3];
        for (int i = 0; i < 3; i++) ujung[i] = a[i] + (g_ujung[n][i] - a[i]) * maju;
        float sapu = t < 600 ? (600 - t) / 600.0f : 0.0f;
        float kaki[3];
        float tanah = posisi(me, kaki) ? kaki[2] - 0.93f : a[2] - 1.5f;
        rantaiHidup(a, ujung, now, lendut * 0.5f + 0.06f, g_sisi * sapu * 3.5f, tanah);
    }
}
static void dorong(int ent, const float* dari, const float* ke, float laju) {
    float x = ke[0] - dari[0], y = ke[1] - dari[1], z = ke[2] - dari[2];
    float j = sqrtf(x * x + y * y + z * z) + 0.01f;
    native("SET_ENTITY_VELOCITY", A(ent), F(x / j * laju), F(y / j * laju), F(z / j * laju + 4.0f));
}
static void ikat(int ent);
static bool posisi(int ent, float* p);
static float g_bentur[3];
static int g_benturMulai = 0, g_efek = 0;
static void hajar(int ped, int damage) {
    ikat(ped);
    int now = native("GET_GAME_TIMER");
    if (now - g_benturMulai > 120 && posisi(ped, g_bentur)) {  // sekali aja walau korbannya banyak
        g_benturMulai = now;
        ptfx("exp_grd_petrol_pump", g_bentur, 0.35f);
        native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.25f));
    }
    native("SET_PED_TO_RAGDOLL", A(ped), A(3000), A(3000), A(0), A(0), A(0), A(0));
    native("APPLY_DAMAGE_TO_PED", A(ped), A(g_amuk ? damage * 3 : damage), A(1), A(0));
}
static int sekitar(int me, float radius, int* hasil) {
    uint64_t daftar[34] = {16};
    int n = native("GET_PED_NEARBY_PEDS", A(me), (uint64_t)(uintptr_t)daftar, A(-1)), k = 0;
    float a[3], b[3];
    if (!posisi(me, a)) return 0;
    for (int i = 0; i < n && i < 16; i++) {
        int ped = (int)daftar[i + 1];
        if (!ped || ped == me || !posisi(ped, b)) continue;
        if ((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]) < radius * radius) hasil[k++] = ped;
    }
    return k;
}
// ===== Rantai pake model 3D asli (gr_chain_*.ydr), panjangnya ke arah sumbu X =====
struct Model { const char* nama; float panjang; };
static const Model MATA[] = { {"gr_chain_julio", 0.18f}, {"gr_chain_large", 0.55f}, {"gr_chain_giant", 1.65f} };
#define MAKS 220
static int g_obj[MAKS], g_jenis[MAKS], g_pakai = 0;

#define MAKS_API 32  // kurangin kalo patah-patah
static int g_fx[MAKS_API], g_nApi = 0;
static float g_sisaApi = 0;
static void matiApi(int i) {
    if (g_fx[i]) {
        native("STOP_PARTICLE_FX_LOOPED", A(g_fx[i]), A(0));
        native("REMOVE_PARTICLE_FX", A(g_fx[i]), A(0));
    }
    g_fx[i] = 0;
}
static void sisaApi() { for (int i = g_nApi; i < MAKS_API; i++) matiApi(i); }
static void apiTaruh(const float* p) {
    if (g_nApi >= MAKS_API) return;
    int i = g_nApi++;
    if (g_fx[i]) {  // pake ulang, jangan bikin baru (biar gak numpuk)
        native("SET_PARTICLE_FX_LOOPED_OFFSETS", A(g_fx[i]), F(p[0]), F(p[1]), F(p[2]), F(0.0f), F(0.0f), F(0.0f));
        return;
    }
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    native("USE_PARTICLE_FX_ASSET", S("core"));
    g_fx[i] = native("START_PARTICLE_FX_LOOPED_AT_COORD", S("ent_amb_torch_fire"), F(p[0]), F(p[1]), F(p[2]),
                     F(0.0f), F(0.0f), F(0.0f), F(0.7f), A(0), A(0), A(0), A(0));
}
static void buang(int i) {
    if (!g_obj[i]) return;
    native("SET_ENTITY_AS_MISSION_ENTITY", A(g_obj[i]), A(1), A(1));
    native("SET_ENTITY_VISIBLE", A(g_obj[i]), A(0), A(0));
    uint64_t h[1] = { A(g_obj[i]) };
    native("DELETE_ENTITY", (uint64_t)(uintptr_t)h);
    g_obj[i] = 0;
}
static void hapusRantai() {
    for (int i = 0; i < MAKS; i++) buang(i);
    for (int i = 0; i < MAKS_API; i++) matiApi(i);
    g_pakai = g_nApi = 0;
}
static void sisaRantai() { for (int i = g_pakai; i < MAKS; i++) if (g_obj[i]) native("SET_ENTITY_VISIBLE", A(g_obj[i]), A(0), A(0)); }  // umpetin yang gak kepake

static float g_maju[3] = {0};  // kompensasi telat 1 frame pas di kendaraan
static bool taruh(int jenis, const float* asal, float ry, float rz) {
    float p[3] = { asal[0] + g_maju[0], asal[1] + g_maju[1], asal[2] + g_maju[2] };
    if (g_pakai >= MAKS) return true;
    int h = native("GET_HASH_KEY", S(MATA[jenis].nama));
    native("REQUEST_MODEL", A(h));
    if (!(native("HAS_MODEL_LOADED", A(h)) & 0xff)) return false;
    int i = g_pakai;
    if (g_obj[i] && (g_jenis[i] != jenis || !(native("DOES_ENTITY_EXIST", A(g_obj[i])) & 0xff))) buang(i);
    if (!g_obj[i]) {
        g_obj[i] = native("CREATE_OBJECT", A(h), F(p[0]), F(p[1]), F(p[2]), A(0), A(0), A(0));
        if (!g_obj[i]) return false;
        g_jenis[i] = jenis;
        native("SET_ENTITY_COLLISION", A(g_obj[i]), A(0), A(0));
        native("FREEZE_ENTITY_POSITION", A(g_obj[i]), A(1));
    }
    native("SET_ENTITY_VISIBLE", A(g_obj[i]), A(1), A(0));
    native("SET_ENTITY_COORDS_NO_OFFSET", A(g_obj[i]), F(p[0]), F(p[1]), F(p[2]), A(0), A(0), A(0));
    native("SET_ENTITY_ROTATION", A(g_obj[i]), F(0.0f), F(ry), F(rz), A(2), A(1));
    g_pakai++;
    return true;
}
static bool g_rantaiKecil = false;  // rantai di tangan jangan pake yang raksasa
// sambung potongan rantai dari a ke b
static void garis(const float* a, const float* b) {
    float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float pj = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (pj < 0.01f) return;
    const float sela = g_modeRantai ? 3.0f : 1.0f;  // jarak antar api
    float s = sela - g_sisaApi;
    for (; s <= pj; s += sela) {
        float q[3] = { a[0] + d[0] * s / pj, a[1] + d[1] * s / pj, a[2] + d[2] * s / pj };
        apiTaruh(q);
    }
    g_sisaApi = pj - (s - sela);
    int jenis = pj < 0.2f ? 0 : ((g_dimensi || g_kiamat) && !g_rantaiKecil && pj >= 3.0f ? 2 : 1);  // julio kekecilan, cuma buat lilitan leher
    int n = (int)ceilf(pj / MATA[jenis].panjang);
    float ry = -asinf(d[2] / pj) * 57.29578f, rz = atan2f(d[1], d[0]) * 57.29578f;
    for (int k = 0; k < n; k++) {
        float geser = k * MATA[jenis].panjang;
        if (geser > pj - MATA[jenis].panjang) geser = pj - MATA[jenis].panjang;  // potongan terakhir pas di ujung
        if (geser < 0.0f) geser = 0.0f;
        float p[3] = { a[0] + d[0] / pj * geser, a[1] + d[1] / pj * geser, a[2] + d[2] / pj * geser };
        if (!taruh(jenis, p, ry, rz)) return;  // model belum ke-load
    }
}
// lingkaran rantai, naik = beda tinggi awal ke akhir (jadi spiral)
static void lilit(const float* pusat, float radius, float z, float naik, float putar) {
    float a[3], b[3];
    int n = (int)(radius * 6.2832f / 0.16f);
    if (n < 7) n = 7;
    if (n > 14) n = 14;
    for (int i = 0; i <= n; i++) {
        float s = putar + i * 6.28318f / n;
        b[0] = pusat[0] + cosf(s) * radius;
        b[1] = pusat[1] + sinf(s) * radius;
        b[2] = pusat[2] + z + naik * i / n;
        if (i) garis(a, b);
        memcpy(a, b, sizeof(a));
    }
}
static bool tulang(int ped, int id, float* p) {
    const uint64_t in[] = { A(ped), A(id), F(0.0f), F(0.0f), F(0.0f) };
    return vektor("GET_PED_BONE_COORDS", in, 5, p);
}
static void arahKamera(float* maju) {
    float rot[3] = {0};
    const uint64_t in[] = { A(2) };
    vektor("GET_GAMEPLAY_CAM_ROT", in, 1, rot);
    float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
    maju[0] = -sinf(y) * cosf(p); maju[1] = cosf(y) * cosf(p); maju[2] = sinf(p);
}
static void pegang(int ped, int mode) {
    if (!ped || g_pegang) return;
    g_korban = ped; g_pegang = mode;
    g_pegangMulai = native("GET_GAME_TIMER");
    if (native("IS_ENTITY_A_PED", A(ped)) & 0xff) native("START_ENTITY_FIRE", A(ped));  // orang yang dicekek kebakar
}
static void hadapBidik(int me) {
    if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) return;
    float m[3];
    arahKamera(m);
    native("SET_ENTITY_HEADING", A(me), F(atan2f(-m[0], m[1]) * 57.29578f));
}
static void lempar() {
    float m[3];
    arahKamera(m);
    hadapBidik(native("PLAYER_PED_ID"));
    native("SET_ENTITY_VELOCITY", A(g_korban), F(m[0] * 60.0f), F(m[1] * 60.0f), F(m[2] * 60.0f + 15.0f));
    g_korban = g_pegang = 0;
}
static void jalanPegang(int me, int now) {
    if (!g_pegang) return;
    float aku[3], k[3], tuju[3], m[3], tangan[3], leher[3];
    if (!(native("DOES_ENTITY_EXIST", A(g_korban)) & 0xff) || !posisi(me, aku) || !posisi(g_korban, k)) { g_korban = g_pegang = 0; return; }
    arahKamera(m);
    bool kendaraan = native("IS_ENTITY_A_VEHICLE", A(g_korban)) & 0xff;
    float jarak = g_pegang == 1 ? 3.0f : (kendaraan ? 12.0f : 8.0f);
    tuju[0] = aku[0] + m[0] * jarak; tuju[1] = aku[1] + m[1] * jarak;
    tuju[2] = aku[2] + (g_pegang == 1 ? 1.5f : 1.0f + m[2] * jarak);
    if (!kendaraan) native("SET_PED_TO_RAGDOLL", A(g_korban), A(1000), A(1000), A(0), A(0), A(0), A(0));
    native("SET_ENTITY_VELOCITY", A(g_korban), F((tuju[0] - k[0]) * 6.0f), F((tuju[1] - k[1]) * 6.0f), F((tuju[2] - k[2]) * 6.0f));
    if (kendaraan) {  // mobil: rantai nyambung ke badan mobil
        if (tulang(me, 57005, tangan)) garis(tangan, k);
    } else if (tulang(me, 57005, tangan) && tulang(g_korban, 39317, leher)) {
        garis(tangan, leher);
        lilit(leher, 0.18f, -0.08f, 0.16f, now * 0.006f);
    }
    if (g_pegang == 1 && now - g_pegangMulai > 4000) {  // cekik 4 detik = mati gosong
        native("SET_ENTITY_HEALTH", A(g_korban), A(0), A(0));
        g_korban = g_pegang = 0;
    }
}
// ===== Mode Rantai: tahan serang = rantai diulur ngikutin bidikan kamera =====
static int g_ulur = 0, g_ulurMulai = 0, g_ulurLalu = 0, g_ulurPercik = 0;  // 0 diem, 1 ngulur, 2 narik balik
static bool g_tekan = false, g_ulurPegang = false;
static float g_panjang = 0, g_arah[3];
static void gerak(int me, const char* dict, const char* klip, int flag);
static void lepasPose(int me) { native("CLEAR_PED_SECONDARY_TASK", A(me)); }
// animasi lemparan: ganti dua baris ini kalo mau nyoba klip lain
#define LEMPAR_DICT "weapons@projectile@"
#define LEMPAR_KLIP "throw_m_fb_stand"
#define AYUNAN 350  // ms ancang-ancang sebelum rantai keluar
static int g_combo = 0, g_lambat = 0;
static void animLempar(int me) {  // 3 gaya gantian, badan atas doang
    g_efek = native("GET_GAME_TIMER");
    static const char* D[] = { LEMPAR_DICT, "mob100@silkteam", "mob100@silkteam" };
    static const char* K[] = { LEMPAR_KLIP, "push_forward2", "forcethrow" };
    int i = g_combo++ % 3;
    g_sisi = -g_sisi;
    if (!(native("HAS_ANIM_DICT_LOADED", S(D[i])) & 0xff)) i = 0;
    bool ada = native("HAS_ANIM_DICT_LOADED", S(D[i])) & 0xff;
    native("TASK_PLAY_ANIM", A(me), S(ada ? D[i] : "ghost_skill2"), S(ada ? K[i] : "chain_throw"),
           F(10.0f), F(-2.5f), A(1000), A(48), F(0.0f), A(0), A(0), A(0));
    float tangan[3];
    if (tulang(me, 57005, tangan)) ptfx("exp_grd_molotov", tangan, i == 2 ? 0.9f : 0.5f);  // tangan nyala, hit ke-3 paling gede
    if (tulang(me, 18905, tangan)) ptfx("exp_grd_molotov", tangan, 0.25f);
    float dada[3];
    if (posisi(me, dada)) native("DRAW_LIGHT_WITH_RANGE", F(dada[0]), F(dada[1]), F(dada[2] + 0.5f), A(255), A(110), A(0), F(7.0f), F(14.0f));
    native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.12f));
}
static void waktuNormal() { native("SET_TIME_SCALE", F(1.0f)); g_lambat = 0; }
// rantai bergelombang dari tangan, gelombangnya ngalir ke ujung
static void rantaiHidup(const float* a, const float* b, int now, float ombak, float lengkung, float tanah) {
    float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float pj = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (pj < 0.05f) return;
    float datar = sqrtf(d[0] * d[0] + d[1] * d[1]) + 0.001f;
    float sx = -d[1] / datar, sy = d[0] / datar;  // arah samping
    int n = 6 + (int)(pj / 2.5f);
    if (n > 14) n = 14;
    if (lengkung > pj * 0.4f) lengkung = pj * 0.4f;
    if (lengkung < -pj * 0.4f) lengkung = -pj * 0.4f;
    float lalu[3] = { a[0], a[1], a[2] }, t[3];
    for (int k = 1; k <= n; k++) {
        float u = (float)k / n, amp = sinf(u * 3.14159f) * ombak;  // pangkal & ujung tetep pas
        float fase = u * 11.0f - now * 0.018f;
        t[0] = a[0] + d[0] * u + sx * sinf(fase) * amp;
        t[1] = a[1] + d[1] * u + sy * sinf(fase) * amp;
        t[2] = a[2] + d[2] * u + cosf(fase) * amp;
        float busur = sinf(u * 3.14159f);
        t[0] += sx * busur * lengkung;
        t[1] += sy * busur * lengkung;
        t[2] -= busur * fabsf(lengkung) * 0.6f;  // pas nyabet, tengahnya nyeret tanah
        if (k < n && t[2] < tanah) t[2] = tanah;
        garis(lalu, t);
        memcpy(lalu, t, sizeof(lalu));
    }
}
static void jalanUlur(int me, int now, bool tahan) {
    if (!g_modeRantai) { g_ulur = 0; g_tekan = g_ulurPegang = false; return; }
    float dt = (now - g_ulurLalu) / 1000.0f;
    g_ulurLalu = now;
    if (dt > 0.1f) dt = 0.1f;
    bool diKendaraan = native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff;

    if (g_ulurPegang) {  // lagi nangkep: kamera ngayun korban, lepas tombol = lempar
        if (!g_pegang) { g_ulurPegang = false; lepasPose(me); return; }
        if (!diKendaraan) hadapBidik(me);
        if (!tahan) {
            lempar();
            g_ulurPegang = false;
            lepasPose(me);
            animLempar(me);
            g_jeda = now + 700;
        }
        return;
    }
    if (!g_ulur) return;
    if (now - g_ulurMulai < AYUNAN) {  // masih ancang-ancang
        if (!diKendaraan) hadapBidik(me);
        return;
    }
    float tangan[3], cam[3], m[3], t[3];
    const uint64_t urut[] = { A(2) };
    if (!tulang(me, 57005, tangan) || !vektor("GET_GAMEPLAY_CAM_COORD", urut, 0, cam)) { g_ulur = 0; return; }
    if (!tahan) g_ulur = 2;

    arahKamera(m);
    float jauh[3] = { cam[0] + m[0] * JARAK_RANTAI, cam[1] + m[1] * JARAK_RANTAI, cam[2] + m[2] * JARAK_RANTAI };
    g_kenaEnt = 0;
    if (!kena(me, cam, jauh, t)) memcpy(t, jauh, sizeof(t));

    float d[3] = { t[0] - tangan[0], t[1] - tangan[1], t[2] - tangan[2] };
    float jarak = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 0.001f;
    float halus = dt * 18.0f;  // makin gede makin nempel ke kamera
    if (halus > 1.0f) halus = 1.0f;
    for (int i = 0; i < 3; i++) g_arah[i] += (d[i] / jarak - g_arah[i]) * halus;
    float pj = sqrtf(g_arah[0] * g_arah[0] + g_arah[1] * g_arah[1] + g_arah[2] * g_arah[2]) + 0.001f;

    if (g_ulur == 1) {
        g_panjang += 110.0f * dt;
        if (g_panjang > jarak) g_panjang = jarak;
        if (!diKendaraan) hadapBidik(me);
    } else {
        g_panjang -= 160.0f * dt;
        if (g_panjang <= 0.3f) { g_ulur = 0; lepasPose(me); return; }
    }
    float ujung[3];
    for (int i = 0; i < 3; i++) ujung[i] = tangan[i] + g_arah[i] / pj * g_panjang;

    float ombak = 0.6f - (now - g_ulurMulai - AYUNAN) * 0.001f;  // nyabet dulu, terus anteng
    if (ombak < 0.07f) ombak = 0.07f;
    float sapu = 1.0f - (now - g_ulurMulai - AYUNAN) / 600.0f, kaki[3];
    if (sapu < 0.0f) sapu = 0.0f;
    float tanah = posisi(me, kaki) ? kaki[2] - 0.93f : tangan[2] - 1.5f;
    rantaiHidup(tangan, ujung, now, ombak, g_sisi * sapu * 3.5f, tanah);
    if (g_panjang > 1.0f) lilit(ujung, 0.14f, -0.03f, 0.06f, now * 0.012f);  // kepala rantai muter
    native("DRAW_LIGHT_WITH_RANGE", F(ujung[0]), F(ujung[1]), F(ujung[2]), A(255), A(100), A(0), F(4.0f), F(8.0f));
    if (now >= g_ulurPercik) { g_ulurPercik = now + 120; ptfx("exp_grd_molotov", ujung, 0.12f); }

    // kena: ujung udah nyampe sasaran dan kamera lagi ngebidik orang / mobil
    if (g_ulur == 1 && g_kenaEnt && !g_pegang && g_panjang >= jarak - 0.5f) {
        bool orang = native("IS_ENTITY_A_PED", A(g_kenaEnt)) & 0xff;
        bool mobil = native("IS_ENTITY_A_VEHICLE", A(g_kenaEnt)) & 0xff;
        if (mobil && diKendaraan && g_kenaEnt == native("GET_VEHICLE_PED_IS_IN", A(me), A(0))) mobil = false;
        if (orang || mobil) {
            ptfx("exp_grd_molotov", ujung, 0.6f);
            pegang(g_kenaEnt, 2);
            native("SET_TIME_SCALE", F(0.35f));  // slow motion sebentar
            native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.35f));
            g_lambat = now + 200;
            g_ulur = 0;
            g_ulurPegang = true;
        }
    }
}
// ===== M1: combo cambuk cepet 5 pukulan (kanan, kiri, tusuk, puter, banting) =====
static int g_m1 = 0, g_m1Mulai = 0;  // g_m1: pukulan ke berapa
static bool g_m1Kena = false;
static bool g_m1Motor = false;
static int g_m1Sisi = 0;  // 0 = sabet kanan, 1 = sabet kiri
static const int M1_LAMA[3] = { 500, 900, 800 };  // tusuk, sapuan, hantam
static bool m1Jalan(int now) { return g_m1 && now - g_m1Mulai < (g_m1Motor ? 850 : M1_LAMA[(g_m1 - 1) % 3]); }
// bentuk rantai tiap frame dari animasi V_BoneFlailRight / Left (cm: kanan, depan, atas dari tangan)
static const short FLAIL[2][24][21] = {
{{7,33,10,4,44,8,4,44,8,4,44,8,4,44,8,4,44,8,4,44,8},{7,33,10,5,44,8,5,44,8,5,44,8,5,44,8,5,44,8,5,44,8},{8,33,9,5,43,8,5,43,8,5,43,8,5,43,8,5,43,8,5,43,8},{10,32,9,7,43,7,7,43,7,7,43,7,7,43,7,7,43,7,7,43,7},{11,32,8,8,43,6,8,43,6,8,43,6,8,43,6,8,43,6,8,43,6},{12,33,5,9,43,2,9,43,2,9,43,2,9,43,2,9,43,2,9,44,2},{11,33,-2,9,43,-6,8,44,-6,7,44,-6,7,45,-6,6,45,-6,6,45,-6},{3,34,-7,-3,43,-11,-5,44,-11,-7,45,-11,-9,46,-11,-11,47,-11,-12,47,-11},{-19,29,-8,-29,33,-10,-34,32,-10,-39,31,-10,-44,31,-9,-49,30,-9,-51,30,-9},{-34,8,-6,-44,5,-8,-52,-3,-6,-59,-10,-5,-67,-16,-3,-74,-23,-2,-78,-25,-2},{-35,-1,-4,-45,-5,-6,-56,-21,-4,-65,-35,-2,-74,-52,1,-81,-67,3,-84,-74,4},{-34,8,-4,-44,7,-8,-74,-7,-7,-91,-29,-7,-102,-57,-6,-103,-84,-6,-100,-96,-6},{-21,28,4,-29,35,1,-74,55,5,-115,45,-2,-151,14,-18,-162,-25,-35,-158,-44,-42},{11,29,17,14,39,19,-4,131,46,-63,191,54,-148,219,45,-227,199,22,-253,172,7},{33,0,12,43,3,14,194,38,39,299,122,71,349,254,108,319,386,135,275,433,142},{27,-22,-2,37,-26,-6,134,-202,-17,252,-333,-29,427,-404,-44,603,-382,-57,673,-335,-61},{20,-27,-10,29,-32,-15,-21,-232,-15,-68,-407,-15,-58,-599,-14,15,-765,-12,68,-823,-11},{30,-15,-11,40,-15,-16,64,-156,-11,26,-279,-12,-51,-390,-18,-150,-467,-27,-202,-486,-31},{32,12,-10,38,20,-14,107,16,-3,167,-1,4,219,-33,9,264,-70,12,279,-94,11},{9,33,5,9,44,3,15,51,5,15,62,9,14,70,12,7,74,14,3,76,15},{3,34,9,1,45,7,1,45,7,1,45,7,1,45,7,1,45,7,1,45,7},{5,33,9,3,44,8,3,44,8,3,44,8,3,44,8,3,44,8,3,44,8},{6,33,10,3,44,8,3,44,8,3,44,8,3,44,8,3,44,8,3,44,8},{7,33,10,4,44,8,4,44,8,4,44,8,4,44,8,4,44,8,4,44,8}},
{{7,33,10,4,44,8,4,44,8,4,44,8,4,44,8,4,44,8,4,44,8},{8,33,9,5,44,6,5,44,6,5,44,6,5,44,6,5,44,6,5,44,6},{15,32,3,15,42,0,15,42,0,15,42,0,15,42,0,15,42,0,15,42,0},{24,25,-2,26,36,-4,26,36,-4,26,36,-4,26,36,-4,26,36,-4,26,36,-4},{31,15,-4,37,25,-4,37,25,-4,37,25,-4,37,25,-4,37,25,-4,37,25,-4},{34,4,-8,43,10,-6,43,10,-6,43,10,-6,43,10,-6,43,10,-6,43,10,-6},{33,-1,-12,43,2,-10,43,2,-10,43,2,-10,43,2,-10,43,2,-10,43,2,-10},{31,-5,-15,42,-6,-14,42,-6,-14,42,-6,-14,42,-6,-14,42,-6,-14,42,-6,-14},{28,-13,-16,38,-19,-15,39,-20,-14,39,-20,-13,39,-21,-11,39,-21,-10,39,-21,-10},{26,-22,-5,33,-30,0,31,-38,3,27,-44,6,21,-47,12,15,-47,17,12,-45,19},{31,-16,7,34,-23,15,28,-42,12,17,-55,10,1,-62,11,-16,-62,13,-23,-58,15},{22,20,19,28,15,26,53,-14,18,61,-44,9,52,-77,-3,31,-100,-14,15,-102,-16},{-13,26,19,-8,32,27,64,65,44,133,63,48,195,24,36,228,-34,14,219,-65,2},{-31,14,6,-42,17,8,-146,141,70,-159,279,135,-72,402,191,66,463,215,133,439,203},{-33,-9,-8,-41,-17,-8,-237,-101,-11,-425,-89,-3,-596,11,21,-708,160,49,-699,246,68},{-16,-30,-9,-24,-37,-9,-102,-193,-11,-149,-338,-14,-168,-499,-13,-165,-651,-12,-172,-723,-11},{-23,-27,-3,-31,-28,4,-19,-159,-1,40,-257,-10,151,-306,-21,266,-299,-30,318,-284,-33},{-32,-6,14,-32,-12,23,-46,-106,16,-16,-185,14,57,-236,19,135,-265,25,174,-276,29},{-26,13,20,-34,8,26,-88,-19,30,-119,-62,31,-140,-115,31,-170,-159,32,-188,-177,33},{20,28,-7,17,38,-8,-8,49,-3,-30,51,7,-53,52,18,-74,63,21,-82,71,19},{15,32,2,12,42,1,12,42,1,12,42,1,12,42,1,12,42,1,12,42,1},{12,32,8,9,42,7,9,42,7,9,42,7,9,42,7,9,42,7,9,42,7},{10,32,11,7,43,9,7,43,9,7,43,9,7,43,9,7,43,9,7,43,9},{7,33,11,5,43,9,5,43,9,5,43,9,5,43,8,5,43,8,5,43,8}}
};
static void jalanM1Motor(int me, int now) {
    float h[3], f[3];
    const uint64_t in[] = { A(me) };
    if (!tulang(me, 57005, h) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f)) return;
    float u = (now - g_m1Mulai) / 850.0f * 23.0f;
    if (u > 22.999f) u = 22.999f;
    int i = (int)u;
    float k = u - i, titik[8][3];
    memcpy(titik[0], h, sizeof(h));
    for (int b = 0; b < 7; b++) {
        float v[3];
        for (int j = 0; j < 3; j++) v[j] = (FLAIL[g_m1Sisi][i][b * 3 + j] * (1.0f - k) + FLAIL[g_m1Sisi][i + 1][b * 3 + j] * k) * 0.01f;
        titik[b + 1][0] = h[0] + f[1] * v[0] + f[0] * v[1];
        titik[b + 1][1] = h[1] - f[0] * v[0] + f[1] * v[1];
        titik[b + 1][2] = h[2] + v[2];
        garis(titik[b], titik[b + 1]);
    }
    native("DRAW_LIGHT_WITH_RANGE", F(titik[7][0]), F(titik[7][1]), F(titik[7][2]), A(255), A(130), A(10), F(6.0f), F(10.0f));
    // yang kesabet rantai: sekali per ayunan
    static int udah[16], n = 0, ayunan = 0;
    if (ayunan != g_m1Mulai) { ayunan = g_m1Mulai; n = 0; }
    int ped[16], ada = sekitar(me, 12.0f, ped);
    for (int p = 0; p < ada && n < 16; p++) {
        float q[3];
        bool pernah = false;
        for (int x = 0; x < n; x++) if (udah[x] == ped[p]) pernah = true;
        if (pernah || !posisi(ped[p], q)) continue;
        for (int b = 2; b < 8; b++) {
            float dx = q[0] - titik[b][0], dy = q[1] - titik[b][1], dz = q[2] - titik[b][2];
            if (dx * dx + dy * dy + dz * dz > 3.2f) continue;
            udah[n++] = ped[p];
            hajar(ped[p], 60);
            native("START_ENTITY_FIRE", A(ped[p]));
            dorong(ped[p], h, q, 18.0f);
            ptfx("exp_grd_molotov", q, 0.6f);
            break;
        }
    }
}
// M1 jalan kaki: ayunan kapak Scarecrow (Jab, Sweep, ChargeStrike), kapaknya diganti rantai
// per frame: tangan kanan dari pinggul (cm: kanan, depan, atas), arah senjata (x100)
static const short KAPAK[3][21][6] = {
{{82,21,92,36,-10,-93},{106,7,63,73,41,-55},{73,-39,35,69,40,-60},{27,-70,14,35,-66,-67},{-19,-47,19,-91,-24,-34},{-18,-37,25,-50,70,-51},{-14,-52,27,-38,65,-65},{14,-112,59,-71,10,-70},{89,18,22,-34,-92,-20},{57,158,-28,27,-94,-19},{91,27,-8,75,30,-58},{47,-18,27,49,-50,-72},{47,-17,26,2,-81,-59},{50,-4,22,-29,-76,-58},{72,43,-15,-11,-85,-51},{66,130,22,33,-67,-67},{102,94,98,42,25,-87},{111,16,105,39,50,-77},{110,-14,77,36,-38,-85},{97,-13,81,32,-31,-90},{86,12,88,34,-9,-94}},
{{81,85,64,3,26,-97},{64,-1,82,47,8,-88},{42,-17,75,35,16,-92},{32,-53,40,42,48,-77},{16,-61,11,50,60,-62},{13,-62,9,51,61,-60},{16,-62,10,50,59,-63},{-10,-87,4,53,51,-68},{-58,-100,20,68,-21,-70},{93,-87,59,44,-76,-48},{40,130,-62,37,-84,-40},{-146,25,-44,-93,-2,-37},{-22,152,21,-13,-57,-81},{84,-68,121,63,58,-52},{59,-78,2,-65,-42,-64},{39,-62,5,1,-14,-99},{77,-64,57,0,-12,-99},{67,7,139,58,-7,-81},{69,38,128,34,38,-86},{90,77,70,0,30,-95},{82,84,63,3,26,-96}},
{{82,21,92,36,-10,-93},{97,24,60,57,7,-82},{57,-20,86,77,11,-62},{88,-1,47,74,-54,-41},{54,11,-2,-14,-85,-52},{50,5,8,-28,-79,-55},{61,-3,8,-28,-75,-60},{78,-23,13,-19,-79,-58},{76,-68,30,-19,-69,-70},{38,-104,40,-14,-60,-79},{61,-68,63,-6,-71,-70},{90,-21,42,-2,-81,-58},{93,6,76,9,-91,-40},{62,16,-4,-1,-98,-20},{41,131,-62,15,-96,-22},{52,140,3,25,-83,-50},{65,108,71,34,-47,-82},{85,40,127,42,21,-88},{100,-18,127,29,54,-79},{72,-21,147,47,0,-88},{84,24,94,32,-21,-92}}
};
static void jalanM1Kapak(int me, int now) {
    int gaya = (g_m1 - 1) % 3, t = now - g_m1Mulai;
    float u = t / (float)M1_LAMA[gaya] * 19.999f;
    float tangan[3], pinggul[3], f[3];
    const uint64_t in[] = { A(me) };
    if (!tulang(me, 57005, tangan) || !tulang(me, 11816, pinggul) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f)) return;
    // ambil pose di frame x (boleh pecahan)
    auto pose = [&](float x, float* v) {
        if (x < 0.0f) x = 0.0f;
        int i = (int)x;
        float k = x - i;
        for (int j = 0; j < 6; j++) v[j] = (KAPAK[gaya][i][j] * (1.0f - k) + KAPAK[gaya][i + 1][j] * k) * 0.01f;
    };
    float v[6];
    pose(u, v);
    float q[3] = { pinggul[0] + (f[1] * v[0] + f[0] * v[1]) * 0.65f, pinggul[1] + (-f[0] * v[0] + f[1] * v[1]) * 0.65f, pinggul[2] + v[2] * 0.65f };
    native("SET_IK_TARGET", A(me), A(4), A(0), A(0), F(q[0]), F(q[1]), F(q[2]), A(0), A(60), A(60));

    float titik[9][3], tanah = pinggul[2] - 0.95f;
    float panjang = 6.0f * ease(t / 150.0f) * ease((M1_LAMA[gaya] - t) / 150.0f + 0.3f);
    memcpy(titik[0], tangan, sizeof(tangan));
    for (int b = 1; b <= 8; b++) {  // ujung rantai telat dikit dari pangkal = efek cambuk
        pose(u - b * 0.25f, v);
        float r = v[0] + v[3], d = v[1] + v[4], a = (v[2] + v[5]) * 0.4f;
        float pj = sqrtf(r * r + d * d + a * a) + 0.001f, jauh = panjang * b / 8.0f / pj;
        titik[b][0] = tangan[0] + (f[1] * r + f[0] * d) * jauh;
        titik[b][1] = tangan[1] + (-f[0] * r + f[1] * d) * jauh;
        titik[b][2] = tangan[2] + a * jauh;
        if (titik[b][2] < tanah) titik[b][2] = tanah;
        garis(titik[b - 1], titik[b]);
    }
    lilit(titik[8], 0.18f, -0.04f, 0.08f, now * 0.02f);
    native("DRAW_LIGHT_WITH_RANGE", F(titik[8][0]), F(titik[8][1]), F(titik[8][2]), A(255), A(130), A(10), F(5.0f), F(10.0f));

    static int udah[16], n = 0, ayunan = 0;  // sekali kena per ayunan
    if (ayunan != g_m1Mulai) { ayunan = g_m1Mulai; n = 0; }
    int ped[16], ada = sekitar(me, 7.0f, ped);
    for (int p = 0; p < ada && n < 16; p++) {
        float o[3];
        bool pernah = false;
        for (int x = 0; x < n; x++) if (udah[x] == ped[p]) pernah = true;
        if (pernah || !posisi(ped[p], o)) continue;
        for (int b = 1; b <= 8; b++) {
            float dx = o[0] - titik[b][0], dy = o[1] - titik[b][1], dz = o[2] - titik[b][2];
            if (dx * dx + dy * dy + dz * dz > 2.2f) continue;
            udah[n++] = ped[p];
            hajar(ped[p], gaya == 2 ? 90 : 30);
            ptfx("exp_grd_molotov", o, 0.5f);
            if (gaya) { native("START_ENTITY_FIRE", A(ped[p])); dorong(ped[p], pinggul, o, gaya == 2 ? 22.0f : 14.0f); }
            break;
        }
    }
}
static void mulaiM1(int me, int now) {
    native("REQUEST_ANIM_DICT", S("rider_handal"));  // disiapin dari awal
    if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) {  // di motor: sabetan samping, ngikutin arah kamera
        if (m1Jalan(now) && now - g_m1Mulai < 650) return;
        float f[3], m[3];
        const uint64_t in[] = { A(me) };
        if (!vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f)) return;
        arahKamera(m);
        float silang = f[0] * m[1] - f[1] * m[0];
        g_m1Sisi = silang > 0.25f ? 1 : (silang < -0.25f ? 0 : !g_m1Sisi);  // lurus = gantian
        g_m1 = 1; g_m1Mulai = now; g_m1Motor = true; g_rantaiSampai = 0;
        animLempar(me);
        // animasi bikinan sendiri: rider_handal.ycd (ganti 0 kalo badannya malah diem)
#define PAKE_ANIM_RIDER 1
        native("REQUEST_ANIM_DICT", S("rider_handal"));
        if (PAKE_ANIM_RIDER && (native("HAS_ANIM_DICT_LOADED", S("rider_handal")) & 0xff))
        {  // stop dulu, biar tiap M1 mulai lagi dari awal
            native("STOP_ANIM_TASK", A(me), S("rider_handal"), S("v_boneflailleft"), F(-8.0f));
            native("TASK_PLAY_ANIM", A(me), S("rider_handal"), S("v_boneflailleft"), F(8.0f), F(-4.0f), A(900), A(48), F(0.0f), A(0), A(0), A(0));
        }
        return;
    }
    g_m1Motor = false;
    if (g_m1 && now - g_m1Mulai < M1_LAMA[(g_m1 - 1) % 3] * 3 / 4) return;  // tunggu ayunan hampir kelar
    g_m1 = (g_m1 && now - g_m1Mulai < 1600) ? g_m1 % 3 + 1 : 1;
    g_m1Mulai = now; g_rantaiSampai = 0;
    hadapBidik(me);
    const char* D = "melee@unarmed@streamed_core";  // badan ikut gerak walau IK gak didukung
    const char* K[] = { "heavy_punch_b", "heavy_punch_a", "ground_attack_on_spot" };
    if (native("HAS_ANIM_DICT_LOADED", S(D)) & 0xff)
        native("TASK_PLAY_ANIM", A(me), S(D), S(K[g_m1 - 1]), F(12.0f), F(-4.0f), A(M1_LAMA[g_m1 - 1]), A(48), F(0.0f), A(0), A(0), A(0));
    native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(g_m1 == 3 ? 0.35f : 0.1f));
}
static void jalanM1(int me, int now) {
    if (!m1Jalan(now)) return;
    if (g_m1Motor) jalanM1Motor(me, now);
    else jalanM1Kapak(me, now);
}

// true = tombol serang dipake mode rantai
static bool tombolUlur(int me, int now, bool baru, bool tahan) {
    if (!g_modeRantai || g_pilih != 19 || g_cast) { g_tekan = false; return false; }
    static int mulaiTekan = 0;
    if (baru && !g_pegang) { g_tekan = true; mulaiTekan = now; }
    if (!g_tekan) return g_ulurPegang;
    if (!tahan) {
        g_tekan = false;
        if (now - mulaiTekan < 220 && !g_ulur) {
            float m[3];
            arahKamera(m);
            if (m[2] < -0.65f) g_modeRantai = false;  // tap sambil liat ke tanah = matiin mode
            else mulaiM1(me, now);
        }
    } else if (now - mulaiTekan >= 220) {
        g_tekan = false;
        g_ulur = 1; g_ulurMulai = g_ulurLalu = now; g_panjang = 0.3f; g_rantaiSampai = 0;
        arahKamera(g_arah);
        animLempar(me);
    }
    return true;
}
#define NTALI 11
static float g_tali[NTALI][3], g_taliLama[NTALI][3];
static int g_taliWaktu = 0;
static void taliLemes(const float* tangan, float tanah, int now) {
    int beda = now - g_taliWaktu;
    g_taliWaktu = now;
    if (beda > 250) for (int i = 0; i < NTALI; i++) {  // baru nyala: mulai ngegantung di tangan
        memcpy(g_tali[i], tangan, sizeof(g_tali[i]));
        g_tali[i][2] -= i * 0.05f;
        memcpy(g_taliLama[i], g_tali[i], sizeof(g_tali[i]));
    }
    float dt = beda > 100 ? 0.1f : beda / 1000.0f;
    // geser seluruh rantai sejauh tangan pindah, biar gak ketinggalan pas ngebut
    float pindah[3] = { tangan[0] - g_tali[0][0], tangan[1] - g_tali[0][1], tangan[2] - g_tali[0][2] };
    for (int i = 1; i < NTALI; i++)
        for (int k = 0; k < 3; k++) { g_tali[i][k] += pindah[k]; g_taliLama[i][k] += pindah[k]; }
    for (int i = 1; i < NTALI; i++)
        for (int k = 0; k < 3; k++) {
            float laju = (g_tali[i][k] - g_taliLama[i][k]) * 0.88f;
            g_taliLama[i][k] = g_tali[i][k];
            g_tali[i][k] += laju - (k == 2 ? 9.8f * dt * dt : 0.0f);
        }
    memcpy(g_tali[0], tangan, sizeof(g_tali[0]));
    for (int ulang = 0; ulang < 6; ulang++)
        for (int i = 1; i < NTALI; i++) {
            float d[3];
            for (int k = 0; k < 3; k++) d[k] = g_tali[i][k] - g_tali[i - 1][k];
            float j = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 0.0001f, geser = (j - 0.45f) / j;
            float bagi = i == 1 ? 1.0f : 0.5f;  // titik di tangan gak ikut gerak
            for (int k = 0; k < 3; k++) {
                g_tali[i][k] -= d[k] * geser * bagi;
                if (i > 1) g_tali[i - 1][k] += d[k] * geser * bagi;
            }
            if (g_tali[i][2] < tanah) g_tali[i][2] = tanah;
        }
    for (int i = 1; i < NTALI; i++) garis(g_tali[i - 1], g_tali[i]);
}
static void kamera(const float* p, float sudut, float jarak, float tinggi, float lihat, float fov);
static void tutupKamera(int halus);
static void bola(float x, float y, float z, int jenis, bool bunyi) {
    native("ADD_EXPLOSION", F(x), F(y), F(z), A(jenis), F(0.0f), A(bunyi), A(0), F(0.0f), A(1));
}
// ===== JAMUR KIAMAT: ledakan + api digedein, ditumpuk dari bawah ke atas, diulang terus biar bentuknya utuh =====
static void jamurKiamat(const float* c, float tanah, int t, int now) {
    static float T[31][4];  // x, y, z, besar api
    static int urut = 0, jeda = 0;
    if (t < 100) {
        urut = 0; jeda = 0;
        int n = 0;
        auto cincin = [&](int jumlah, float rad, float z, float besar) {
            for (int i = 0; i < jumlah; i++) {
                float a = i * 6.28318f / jumlah + z;
                T[n][0] = cosf(a) * rad; T[n][1] = sinf(a) * rad; T[n][2] = z; T[n][3] = besar; n++;
            }
        };
        for (int i = 0; i < 8; i++) cincin(1, 2.0f, 2.0f + i * 5.5f, i == 0 ? 20.0f : 11.0f);  // batang
        cincin(6, 13.0f, 44.0f, 13.0f);   // bawah tudung
        cincin(10, 22.0f, 50.0f, 16.0f);  // bibir tudung
        cincin(6, 12.0f, 59.0f, 18.0f);   // kubah
        cincin(1, 0.0f, 65.0f, 24.0f);    // puncak
    }
    if (t < 0 || t > 4400 || now < jeda) return;
    jeda = now + 50;
    for (int k = 0; k < 2; k++, urut++) {
        const float* q = T[urut % 31];
        float x = c[0] + q[0], y = c[1] + q[1], z = tanah + q[2];
        bola(x, y, z, 5, urut % 12 == 0);
        float pos[3] = { x, y, z };
        ptfx("exp_grd_petrol_pump", pos, q[3]);
    }
}
// ===== BOM ATOM: kilatan, bola api, gelombang kejut, batang + kepala jamur. Gak nyentuh kamera. =====
static void bomAtom(const float* c, float tanah, int t, float H, int now) {
    static int jeda = 0, langkah = 0;
    if (t < 0 || t > 5500) return;
    if (t < 450) {  // kilatan putih nyilauin
        int a = (int)(235.0f * (1.0f - t / 450.0f));
        native("DRAW_RECT", F(0.5f), F(0.5f), F(1.0f), F(1.0f), A(255), A(245), A(220), A(a), A(0));
    }
    if (now < jeda) return;  // dibatesin biar HP gak ngelag
    jeda = now + 160;
    langkah++;
    float u = ease(t / 2200.0f), tinggi = 4.0f + H * u, lebar = H * (0.18f + 0.42f * u);
    if (t < 900) {  // bola api awal
        float q[3] = { c[0], c[1], tanah + 2.0f + t * 0.008f };
        ptfx("exp_grd_petrol_pump", q, H * 0.4f);
    }
    for (int i = 0; i < 4; i++) {  // batang jamur, bergulung naik
        float f = (i + (langkah % 3) / 3.0f) / 4.0f;
        float q[3] = { c[0], c[1], tanah + tinggi * f };
        ptfx(i % 2 ? "exp_grd_grenade_smoke" : "exp_grd_petrol_pump", q, H * 0.11f);
    }
    for (int i = 0; i < 6; i++) {  // kepala jamur: bibir luar + kubah atas
        float a = i * 1.0472f + langkah * 0.37f;
        float q[3] = { c[0] + cosf(a) * lebar, c[1] + sinf(a) * lebar, tanah + tinggi };
        ptfx(i % 2 ? "exp_grd_grenade_smoke" : "exp_grd_petrol_pump", q, H * 0.14f);
        if (i % 2 == 0) {
            float k[3] = { c[0] + cosf(a) * lebar * 0.5f, c[1] + sinf(a) * lebar * 0.5f, tanah + tinggi + H * 0.14f };
            ptfx("exp_grd_petrol_pump", k, H * 0.18f);
        }
    }
    if (t < 1800) {  // gelombang kejut nyapu tanah
        float rad = 4.0f + t * 0.03f;
        for (int i = 0; i < 8; i++) {
            float a = i * 0.785398f + langkah * 0.2f;
            float q[3] = { c[0] + cosf(a) * rad, c[1] + sinf(a) * rad, tanah + 0.3f };
            ptfx("exp_grd_grenade_smoke", q, 2.5f);
        }
    }
}
// ===== Jamur atom 3D (dari "Explosion as Solid" by saeed khalili, CC BY; polygon dikurangi) =====
static const short JAMUR_V[] = {
-462,375,78,-475,335,106,-466,278,106,-380,416,53,-389,393,88,-407,319,106,-402,276,97,-357,412,63,-307,293,46,-302,279,54,
-314,330,104,-319,271,79,-285,334,169,-262,292,59,-250,262,55,-258,318,107,-225,262,102,-215,169,80,-204,126,78,-242,324,189,
-215,270,160,-137,457,53,-158,413,53,-160,236,44,-138,82,40,-148,451,78,-133,409,94,-151,323,102,-166,247,100,-164,172,79,
-134,75,73,-152,410,172,-170,345,180,-193,279,160,-107,409,35,-85,153,47,-90,94,47,-114,402,100,-97,302,96,-86,249,87,
-94,177,79,-88,98,68,345,296,62,343,258,48,334,417,132,344,326,95,350,406,163,414,468,52,411,315,51,398,255,48,
417,485,111,374,418,139,400,306,84,403,489,184,398,419,200,424,357,194,422,458,230,429,409,229,456,457,48,463,403,49,
481,343,43,458,237,42,456,206,45,457,475,123,472,411,113,475,343,101,463,476,177,494,414,190,496,358,194,464,394,232,
450,367,228,-361,-7,779,-363,-53,782,-365,77,848,-371,-7,827,-373,-71,827,-361,-145,836,-370,81,896,-363,10,891,-373,-68,900,
-297,0,701,-297,79,751,-318,8,746,-314,-66,744,-309,-137,768,-313,160,845,-346,92,819,-346,28,829,-356,-104,805,-346,-153,822,
-304,-201,845,-292,213,919,-327,171,903,-345,107,920,-329,2,915,-329,-54,940,-317,-162,907,-295,-198,876,-283,212,955,-305,175,962,
-315,65,965,-300,20,961,-307,-63,963,-301,-126,963,-247,98,685,-253,1,693,-221,-54,701,-225,230,778,-220,162,755,-236,108,736,
-256,-18,727,-241,-73,747,-249,-137,775,-207,224,800,-227,158,832,-214,111,791,-233,-159,819,-265,-199,851,-258,216,934,-228,177,897,
-216,-94,933,-231,-151,909,-263,-199,881,-253,214,960,-228,184,982,-214,82,997,-232,6,986,-250,-71,966,-255,-125,959,-122,-72,542,
-144,73,607,-145,-61,617,-140,95,634,-151,-81,666,-127,-123,697,-193,131,747,-194,113,748,-179,-77,722,-149,-140,755,-161,230,839,
-172,185,852,-176,-102,861,-169,-146,836,-127,218,870,-156,169,903,-144,81,930,-146,7,914,-162,-66,895,-182,-130,878,-173,152,978,
-157,91,978,-181,20,969,-37,214,358,-43,205,359,-70,-15,510,-65,-48,515,-100,64,600,-86,17,585,-68,-60,588,-113,98,634,
-72,-91,650,-70,-134,677,-79,-162,755,-63,274,859,-44,-26,865,-49,-66,865,-71,-156,833,-74,238,891,-78,161,891,-76,103,906,
-76,5,908,-81,-53,881,34,166,299,15,217,356,25,186,348,27,224,458,25,191,421,5,-25,460,-3,-76,443,2,-136,454,
26,253,502,-10,-4,493,-6,-71,491,-6,-150,490,-12,-236,521,24,241,600,-36,-27,566,-25,-94,597,7,-148,597,-2,-224,580,
3,-318,588,25,-365,602,24,295,691,21,275,651,4,-87,677,-11,-139,661,22,-237,649,28,-308,653,38,-367,643,9,306,757,
36,284,783,13,-95,716,10,-155,739,21,-198,748,22,305,813,26,264,849,-23,134,864,-15,124,865,8,-80,848,2,-147,837,
-1,235,884,2,164,886,4,91,906,-11,-2,917,22,-48,895,22,59,958,14,20,960,81,148,291,114,120,284,72,152,329,
114,101,351,120,3,368,120,-32,384,70,233,451,85,160,441,98,108,436,120,6,408,87,-91,436,101,-123,455,86,254,509,
121,184,470,99,-253,532,75,-306,531,88,291,627,82,250,598,118,201,609,108,-99,622,82,-150,606,85,-249,593,92,-307,580,
80,-371,603,89,306,673,87,277,636,89,-98,673,84,-145,659,79,-240,640,67,-318,656,71,-368,649,87,314,731,102,252,769,
119,-87,759,66,-148,733,54,-199,749,54,296,800,86,252,820,92,207,864,94,-83,837,66,-126,810,111,220,880,86,177,902,
76,81,913,88,23,923,79,-63,892,50,56,954,57,22,956,132,95,362,129,21,353,136,217,462,153,164,463,151,87,439,
150,6,422,169,-68,433,172,-131,458,156,227,510,173,184,501,176,97,472,178,-103,477,182,-145,479,140,-247,528,174,-286,535,
153,223,584,151,196,592,191,-2,610,178,-80,616,142,-145,614,156,-242,595,187,-284,588,149,309,679,167,247,653,155,192,636,
180,6,677,162,-78,669,149,-126,684,129,-220,631,151,311,734,167,265,755,188,-3,740,159,-67,743,156,-135,715,167,239,836,
172,-9,829,152,-65,805,152,223,886,161,167,925,158,91,930,150,12,892,204,210,465,226,144,465,243,98,454,233,8,428,
245,-68,439,250,-127,462,214,-207,461,235,232,527,237,168,485,240,112,474,251,-93,472,230,-149,477,259,-224,511,247,-294,537,
240,234,564,245,175,595,243,5,603,244,-70,601,264,-145,620,231,-225,609,243,-312,578,229,242,685,251,168,677,264,95,682,
248,26,650,228,-102,632,260,-161,636,244,-230,649,276,-297,657,232,255,749,269,161,746,263,96,746,232,15,759,234,224,822,
269,175,831,276,85,824,246,11,830,222,218,885,249,164,897,243,90,905,230,27,891,306,91,457,321,0,442,313,-51,448,
312,-134,458,312,214,528,334,172,498,339,86,479,348,11,504,328,-63,495,326,-165,509,306,-217,521,285,-280,546,296,223,571,
322,183,596,328,-14,591,331,-67,588,337,-152,601,327,-234,591,305,-291,592,345,212,653,309,167,669,302,84,677,316,6,659,
333,-44,646,316,-158,644,302,-227,645,302,-290,646,331,146,731,329,98,726,322,49,708,287,154,830,286,117,826,365,-28,465,
381,152,522,382,86,508,374,12,499,370,-64,515,372,-138,534,386,212,614,396,172,581,412,82,601,388,11,590,372,-48,583,
370,-136,566,384,211,670,406,186,677,423,80,667,396,-3,663,379,-45,647,391,157,722,394,106,730,448,144,606,449,104,614,
454,152,667,455,108,659,-282,167,544,-284,214,622,-289,174,592,-278,129,626,-288,222,648,-288,175,646,-278,128,628,-291,13,682,
-204,70,35,-209,25,41,-220,-73,19,-213,-144,24,-202,52,70,-209,20,81,-258,157,542,-208,314,592,-232,244,609,-238,167,581,
-228,96,606,-222,27,611,-205,-77,612,-202,293,680,-230,240,670,-259,171,682,-246,87,656,-235,9,666,-215,-66,660,-207,309,742,
-227,257,746,-224,180,729,-245,124,726,-250,-17,718,-203,254,791,-133,227,18,-130,166,24,-169,76,44,-170,8,39,-160,-93,29,
-158,-145,25,-147,-229,18,-146,75,79,-161,10,84,-125,-88,71,-138,157,337,-139,103,366,-131,143,395,-135,118,397,-124,294,540,
-126,272,539,-119,130,503,-123,95,502,-159,303,589,-158,266,588,-167,169,606,-181,93,603,-170,11,609,-174,-74,603,-143,375,700,
-157,322,672,-174,252,659,-143,146,644,-144,110,648,-189,7,647,-178,-73,648,-141,381,736,-154,328,763,-161,273,778,-150,254,817,
-126,221,870,-101,225,20,-66,174,33,-80,113,21,-80,-18,44,-74,-83,27,-80,-147,23,-102,-224,19,-72,158,106,-86,116,101,
-90,-13,77,-106,-71,79,-49,140,187,-48,102,180,-48,40,202,-51,137,296,-42,118,266,-54,233,359,-83,160,357,-80,101,353,
-75,217,396,-69,171,430,-72,97,427,-76,303,533,-85,259,529,-57,161,504,-79,90,507,-63,25,519,-37,370,601,-77,323,586,
-67,243,577,-67,177,595,-64,81,595,-78,44,579,-76,375,687,-66,335,672,-51,280,686,-94,146,650,-92,117,646,-101,374,730,
-73,334,744,-69,288,732,-77,311,811,-91,263,849,-94,243,876,-4,162,31,13,106,16,-26,-22,50,-8,-80,39,6,-152,28,
3,179,109,11,-77,101,15,-147,102,31,-204,129,42,210,167,10,161,187,-22,104,200,-34,33,212,27,-142,149,33,-214,157,
-10,145,272,-7,98,258,-19,39,268,42,-141,302,-11,230,364,-4,167,348,-7,84,344,-16,18,379,-11,221,436,-18,181,427,
-20,75,420,-15,10,433,41,-182,430,-13,228,506,-25,195,506,-25,75,499,-17,17,491,-14,376,598,-12,338,594,-19,246,599,
-28,165,570,-24,107,571,-22,325,655,-20,270,658,-5,309,762,-6,307,828,2,277,862,96,236,61,70,159,38,55,114,17,
103,-76,10,81,-135,33,100,314,120,79,250,106,70,173,108,86,-161,92,90,-209,109,103,314,167,86,242,166,75,181,179,
117,-51,221,92,-227,182,83,149,251,118,112,282,115,-83,257,107,-153,285,90,-214,269,119,90,322,119,-14,361,105,-66,367,
91,-149,340,115,-198,320,100,-97,414,97,-163,443,94,-227,447,88,-279,465,98,-258,498,76,-297,505,71,-357,539,92,-340,553,
81,-363,577,180,323,51,152,258,58,181,-30,14,173,-73,22,166,-132,37,162,328,96,167,260,89,153,171,111,192,-90,74,
157,-152,105,133,-208,118,157,312,167,163,262,167,133,144,173,161,63,190,173,8,205,168,-62,204,152,-156,187,145,-222,184,
129,140,238,145,87,268,151,6,265,141,-80,277,167,-149,261,146,-203,270,128,66,320,132,3,332,158,-77,353,169,-144,361,
154,-199,323,125,-21,394,144,-82,409,157,-146,450,165,-231,450,185,-282,463,142,-253,502,172,-285,499,214,323,55,209,282,62,
244,-21,37,240,-61,28,226,-132,17,232,326,108,220,269,99,226,52,139,254,4,119,246,-70,103,232,-134,101,219,51,179,
246,11,183,227,-56,175,223,-132,163,223,-8,230,213,-150,286,211,-108,321,220,-137,332,241,-150,452,222,-234,457,216,-282,460,
245,-170,476,244,-227,492,230,-290,497,305,-10,129,302,-44,117,301,3,165,303,-46,167,298,-146,452,322,-179,480,287,-240,518,
-360,16,786,-367,3,821,-376,-70,845,-361,-163,862,-359,80,925,-363,-2,888,-369,-76,895,-302,94,774,-332,8,772,-319,-96,748,
-304,-139,762,-309,140,827,-316,116,803,-344,13,822,-355,-109,850,-318,-170,810,-294,-196,822,-337,108,938,-330,-9,927,-351,-89,911,
-333,-135,907,-301,158,972,-307,88,965,-294,30,966,-215,249,17,-210,174,19,-214,72,21,-241,9,17,-223,-77,17,-229,136,788,
-227,106,757,-247,-89,751,-256,-125,755,-245,142,816,-247,118,797,-241,-110,788,-231,-148,800,-211,-95,922,-219,-136,909,-239,165,1000,
-236,78,987,-239,32,994,-243,-76,961,-158,248,20,-166,157,24,-158,98,25,-159,0,12,-152,-68,21,-139,-123,45,-170,134,72,
-141,91,92,-151,19,108,-129,-89,106,-128,-119,112,-121,-100,158,-147,-146,209,-136,-26,280,-148,-68,265,-154,-129,248,-148,121,372,
-128,-27,318,-138,-60,326,-139,-132,328,-143,132,396,-147,124,398,-124,-71,543,-125,-12,618,-126,-69,588,-121,-27,630,-166,-61,690,
-143,-98,863,-168,-129,854,-152,158,920,-147,107,927,-157,2,924,-170,-71,903,-187,-119,890,-150,146,964,-153,101,967,-172,3,963,
-186,-38,958,-115,231,18,-87,157,29,-81,91,6,-77,-3,21,-79,-71,21,-100,-125,49,-85,90,121,-73,11,97,-91,-78,115,
-111,-117,92,-61,68,161,-49,15,186,-73,-72,190,-63,-133,205,-81,-22,290,-73,-73,258,-83,-125,268,-69,-23,320,-70,-69,350,
-71,-138,338,-78,-21,532,-85,-53,520,-40,-142,537,-88,-4,588,-86,-57,579,-40,-145,550,-60,-142,686,-71,-153,734,-44,-28,863,
-73,-70,864,-65,-159,830,-76,-81,875,-79,-115,871,-10,78,9,-2,18,5,-1,-68,12,-10,-11,117,1,-53,113,21,-171,143,
15,-204,142,-11,0,188,-17,-85,167,-11,-158,186,16,-220,178,5,56,301,-13,-2,269,-13,-75,280,13,-145,261,34,-213,239,
35,184,359,8,72,338,-14,11,337,8,-74,351,-10,-143,340,20,215,462,-12,166,413,-28,-26,393,13,-87,406,18,-154,428,
9,-227,436,14,-274,465,35,264,481,-1,200,468,-20,-12,540,-13,-81,512,-27,-143,528,3,-252,493,18,-310,519,14,-372,527,
-21,-15,549,-18,-95,580,-7,-139,576,-3,-236,595,-4,-298,588,7,-379,568,41,289,671,-12,-83,678,-20,-136,692,-3,-235,641,
4,-290,650,39,294,768,15,-108,720,-4,-158,741,4,-196,761,-16,-28,858,-19,-57,853,4,-154,820,-14,-6,906,107,231,50,
101,171,29,94,100,16,91,4,8,73,-55,0,99,239,102,100,201,105,55,-233,183,46,-97,299,56,-158,296,56,-219,255,
65,153,356,103,110,366,59,-87,347,67,-137,322,78,229,446,73,177,446,102,114,408,67,-99,427,60,-145,442,62,-239,441,
88,252,483,69,-259,483,61,-301,506,55,-367,530,85,236,607,114,208,608,70,-249,598,90,-299,603,64,-373,578,85,307,671,
92,248,642,92,-96,668,80,-131,680,90,-311,647,79,-370,652,98,307,745,96,272,763,98,-96,753,73,-152,736,55,-197,737,
98,243,819,94,-94,803,61,-126,803,89,151,915,79,110,914,95,1,924,95,-55,902,134,235,52,153,170,36,169,96,23,
159,9,11,151,-56,11,142,247,102,160,175,92,184,87,126,183,45,136,143,141,190,160,98,182,191,26,174,134,141,233,
142,105,237,145,103,368,129,17,361,171,216,463,170,162,463,151,92,419,153,25,438,166,225,486,173,181,492,180,229,580,
175,-96,619,166,-157,618,164,-225,606,171,0,682,166,-76,686,186,-137,659,194,-256,639,134,318,743,146,259,764,177,1,727,
173,-58,738,169,-133,721,149,234,811,196,218,895,178,183,914,159,73,930,164,12,900,128,-43,891,227,156,44,246,88,39,
253,15,28,215,151,85,233,81,101,245,27,90,211,54,148,207,46,152,204,210,465,245,98,450,251,8,423,244,-55,435,
231,238,508,262,167,486,255,100,470,245,-99,475,254,-90,609,231,-163,618,226,-246,610,220,-291,609,249,66,676,233,30,657,
210,-103,632,220,-153,638,226,-254,659,238,-298,659,252,85,735,236,19,732,272,166,824,277,98,811,232,177,906,231,71,911,
295,72,459,303,17,437,292,-75,465,335,74,495,320,-72,499,337,-141,503,320,180,611,349,-169,574,339,213,643,309,169,673,
333,5,686,328,83,723,350,30,712,288,142,823,286,120,821,384,91,529,372,30,520,373,-154,542,414,185,593,392,80,569,
386,26,579,421,202,667,409,60,687,397,15,674,387,72,727,366,15,710,455,167,614,452,116,613,457,172,645,454,108,651,
-470,386,38,-501,327,44,-466,271,43,-467,375,78,-484,338,106,-476,273,92,-378,466,37,-406,408,44,-407,261,36,-378,-372,32,
-363,458,72,-380,399,104,-405,343,110,-428,266,81,-395,-346,72,-371,-357,67,-310,480,40,-330,426,62,-311,457,77,-319,406,107,
-310,331,101,-309,287,74,-302,388,163,-283,353,181,-258,478,40,-230,423,41,-271,295,60,-248,268,32,-274,457,76,-242,399,97,
-260,335,116,-253,283,100,-224,391,171,-243,339,185,-245,282,164,-250,372,229,-253,353,233,-154,472,42,-164,427,43,-146,325,40,
-139,163,25,-138,84,25,-124,-190,23,-134,-238,26,-175,-322,31,-162,459,105,-153,422,102,-151,343,101,-182,453,175,-167,414,176,
-180,354,168,-104,401,44,-107,359,51,-77,146,28,-84,90,26,-104,-189,24,-80,-212,25,-103,-309,31,-110,402,100,-114,366,68,
-116,403,148,102,172,25,195,136,24,177,86,25,266,170,27,229,88,25,258,-238,29,265,-308,33,322,188,29,293,108,25,
362,-111,27,316,-144,31,292,-263,43,295,-298,43,327,-502,37,348,-502,79,404,-100,29,443,-348,61,410,-406,32,381,-464,32,
443,-351,69,378,-490,80,484,-325,40,457,-369,31,466,-344,72,458,-353,66,-441,260,51,-466,273,113,-374,470,36,-386,274,50,
-359,466,69,-409,304,96,-408,278,83,-326,482,44,-304,294,39,-326,275,44,-336,467,74,-320,296,86,-330,272,81,-244,470,39,
-240,425,46,-272,290,64,-241,269,51,-209,176,53,-270,457,75,-258,422,95,-219,293,93,-217,268,100,-207,185,85,-219,318,194,
-221,282,174,-149,296,62,-155,245,52,-161,175,51,-131,78,43,-132,375,131,-155,316,106,-157,247,92,-162,182,77,-129,63,71,
-177,398,176,-167,331,168,-191,287,158,-70,248,48,-72,156,48,-87,101,43,-112,304,91,-92,249,84,-88,189,80,-111,74,70,
-2,236,39,-5,183,41,193,-242,58,201,-238,70,201,-344,83,201,-354,83,261,-137,55,248,-244,49,250,-319,53,261,-383,52,
281,-485,46,246,-168,85,262,-234,98,254,-323,108,258,-374,106,281,-468,68,271,-265,153,259,-314,154,283,-356,162,321,-154,52,
298,-265,51,298,-283,43,297,-395,57,298,-495,53,320,-168,91,312,-244,122,312,-287,114,320,-402,107,323,-466,88,310,-263,168,
323,-318,169,325,-371,168,440,-350,59,409,-387,54,420,-325,128,397,-387,101,381,-460,85,386,-320,155,375,-364,155,446,-348,55,
-410,-264,50,-414,-301,53,-370,-373,42,-381,-260,123,-399,-309,117,-374,-359,97,-377,-294,148,-308,-377,56,-319,-262,138,-315,-315,118,
-323,-362,88,-315,-255,182,-312,-279,174,-227,-327,53,-243,-363,43,-248,-266,121,-234,-313,98,-259,-360,81,-253,-254,193,-237,-301,171,
-159,-335,49,-141,-374,48,-161,-341,99,-152,-365,112,-174,-327,176,-157,-368,157,-110,-343,40,-110,-381,49,-114,-345,101,-114,-363,127,
94,-83,40,74,-126,37,178,-12,46,165,-67,50,170,-137,44,193,-219,51,191,-12,70,191,-62,75,201,-164,67,186,-216,73,
215,1,39,230,-72,44,235,-153,48,229,-220,47,255,-308,50,261,-390,42,275,-446,55,225,-11,75,219,-56,78,238,-175,85,
228,-213,94,260,-320,121,241,-373,106,281,-464,67,363,-109,37,328,-132,51,298,-259,58,297,-313,51,299,-403,55,337,-497,48,
332,-169,101,337,-235,114,308,-301,102,309,-397,113,332,-461,85,324,-263,170,324,-296,168,305,-377,166,400,-102,48,400,-139,49,
438,-202,46,403,-401,50,386,-458,50,414,-102,81,400,-155,99,407,-223,114,423,-291,127,398,-395,99,385,-453,80,396,-251,157,
400,-292,156,389,-359,151,465,-106,57,481,-156,46,478,-227,52,501,-306,50,456,-358,50,470,-107,82,471,-147,91,476,-241,99,
480,-310,98,457,-353,66,-378,-183,50,-397,-228,53,-398,-329,48,-371,-378,41,-377,-185,78,-389,-234,101,-403,-296,120,-369,-297,148,
-318,-167,50,-323,-196,58,-301,-168,104,-324,-219,112,-298,-304,114,-297,-180,177,-315,-217,185,-199,-110,30,-231,-149,47,-235,-171,103,
-223,-225,112,-241,-312,102,-252,-177,172,-236,-225,190,-232,-288,176,-158,6,40,-150,-68,42,-162,-151,59,-143,-234,52,-158,-314,44,
-188,-156,70,-156,-231,100,-143,-303,110,-176,-242,165,-152,-306,167,-95,-13,41,-72,-69,54,-77,-155,55,-72,-214,49,-104,-316,45,
-78,-105,71,-91,-131,73,-93,-217,80,-105,-314,99,-13,-87,46,-10,-146,40,-15,-207,41,439,-103,78,392,-158,108,446,-106,79,
482,-163,92,96,217,37,93,175,44,119,125,33,188,314,46,173,238,40,160,161,46,172,94,44,203,49,30,195,308,78,
191,284,91,129,131,68,140,118,68,248,463,55,254,415,51,244,333,55,240,252,47,242,167,48,229,98,37,226,34,44,
263,482,98,248,414,106,247,314,85,234,267,83,257,176,80,264,126,70,282,475,148,268,407,164,275,362,170,318,502,48,
297,375,61,303,329,59,315,243,46,321,189,46,317,494,110,310,396,111,326,327,98,333,278,84,297,187,80,316,466,154,
320,408,166,335,352,159,378,500,50,367,293,62,394,217,52,408,193,43,374,492,104,391,314,123,381,287,124,376,460,149,
387,393,191,410,348,173,460,182,44,486,373,98,477,343,109,473,372,211,479,343,184,461,375,231,453,367,229,
};
static const unsigned short JAMUR_T[] = {
1,4,0,1,2,5,6,5,2,4,7,3,8,9,10,9,8,11,14,8,9,11,8,10,11,9,16,9,14,16,
15,10,12,12,19,15,14,15,13,14,16,15,28,14,16,28,20,16,27,16,28,18,17,29,30,17,18,30,29,17,
30,18,29,33,20,28,25,21,26,26,22,25,26,22,34,26,37,22,34,22,37,23,29,28,24,36,30,26,32,31,
26,34,37,27,28,39,27,39,38,36,41,30,40,36,35,40,41,36,42,43,45,49,48,43,54,46,44,44,51,54,
46,54,53,47,50,63,47,63,58,52,48,65,65,48,60,49,62,61,51,50,63,50,51,64,53,66,50,50,64,63,
50,66,63,64,51,63,54,56,53,53,56,57,57,66,53,54,55,70,54,57,56,57,54,66,57,54,69,54,67,66,
69,67,54,69,54,70,55,68,70,59,58,63,60,59,64,64,59,63,64,65,60,64,63,66,66,67,64,69,68,67,
71,72,75,71,83,72,74,71,75,71,82,83,72,83,75,73,74,77,73,87,74,93,73,77,86,87,73,86,73,93,
74,75,79,77,74,78,78,74,79,87,74,78,78,74,94,87,94,74,88,76,75,75,89,76,88,75,83,75,89,88,
88,89,76,76,96,89,77,78,94,87,78,94,105,80,82,82,80,110,81,82,87,81,109,82,87,86,81,104,81,109,
82,111,83,110,105,82,109,110,82,111,82,110,83,84,89,89,88,83,116,89,84,84,112,116,85,86,92,85,92,114,
92,86,93,89,90,96,90,116,89,97,96,90,117,97,90,116,117,90,92,98,91,91,118,92,123,91,98,91,123,118,
92,93,99,98,92,99,92,119,114,119,92,118,101,93,94,100,99,93,100,93,101,101,94,95,95,102,94,94,102,101,
95,96,102,101,95,102,96,97,121,102,96,103,121,103,96,122,97,117,122,121,97,123,98,99,124,123,99,101,102,127,
127,126,101,103,128,102,127,102,128,103,121,128,110,104,105,104,110,109,105,106,110,110,106,111,106,133,111,113,107,108,
108,109,115,108,109,135,108,136,109,113,108,114,115,114,108,136,108,135,135,109,136,116,112,111,111,138,112,111,133,137,
138,111,137,112,138,116,113,114,140,140,139,113,119,144,114,140,114,144,121,117,116,116,142,121,138,142,116,122,117,121,
119,118,123,124,119,123,144,119,124,128,121,120,127,128,120,147,127,120,147,120,141,121,142,148,125,149,124,124,149,144,
126,150,125,125,150,149,127,151,126,126,151,150,155,131,129,129,158,155,159,130,132,130,159,156,160,131,133,158,131,155,
160,158,131,137,133,134,134,133,161,133,160,161,138,137,134,161,138,134,138,166,142,138,161,162,138,162,166,143,139,140,
144,143,140,142,141,147,148,142,147,143,144,168,167,143,168,169,144,145,144,169,168,146,145,150,146,170,145,145,170,169,
147,171,146,146,150,151,146,171,170,173,153,152,174,153,173,154,155,157,181,155,154,158,154,157,154,181,157,157,186,154,
154,186,181,157,155,158,155,181,182,186,158,157,194,160,158,158,187,194,161,160,194,160,161,195,195,194,160,195,161,194,
162,202,209,210,163,167,205,163,210,165,164,170,170,164,213,166,208,165,165,170,171,166,209,208,168,210,167,169,212,168,
168,211,210,212,211,168,170,212,169,170,213,212,219,172,174,217,172,219,176,224,174,223,176,175,223,175,180,224,176,223,
177,178,181,183,178,179,178,182,181,183,182,178,182,179,183,179,184,183,185,234,180,229,180,234,188,183,184,184,189,188,
234,185,193,187,188,194,188,189,195,188,189,237,195,194,188,195,188,244,244,188,237,196,195,189,245,189,196,238,237,189,
238,189,245,190,191,197,190,191,240,240,190,239,197,191,198,198,191,240,193,192,241,242,192,193,248,192,199,242,192,241,
241,192,248,242,234,193,193,242,241,195,201,194,202,195,194,195,244,194,202,194,201,194,201,243,244,243,194,201,195,202,
195,251,202,197,245,196,246,197,198,245,197,246,240,247,198,247,246,198,199,205,200,249,199,200,205,199,204,253,199,204,
200,205,254,254,249,200,203,252,202,202,251,209,252,251,202,254,204,205,254,253,204,254,205,210,211,206,207,206,212,207,
211,212,206,207,212,211,256,208,209,214,213,208,262,214,208,208,256,262,209,251,257,257,256,209,211,259,210,210,258,254,
210,259,258,212,259,211,213,216,212,216,215,212,212,215,260,212,260,259,214,262,213,213,261,216,261,213,262,216,264,215,
260,215,263,215,264,263,216,261,264,218,217,220,220,217,219,221,265,220,266,221,220,266,220,265,221,226,222,221,266,226,
221,270,226,265,221,266,221,266,270,227,222,226,223,268,224,267,268,223,225,224,269,224,268,230,274,224,230,224,268,269,
224,274,268,270,227,226,226,227,271,226,266,270,271,270,226,271,228,227,227,270,271,228,271,272,229,234,273,230,268,274,
232,231,239,239,231,238,231,285,238,231,278,285,242,234,233,233,241,242,234,235,281,242,280,234,288,234,242,280,273,234,
281,280,234,234,288,280,280,281,235,289,281,235,237,236,244,237,284,236,244,236,243,243,236,283,236,284,283,238,244,237,
238,237,245,285,237,238,245,237,244,284,237,285,239,238,245,244,238,245,238,285,245,285,293,238,239,245,246,287,241,242,
242,241,288,294,241,248,288,241,287,287,241,294,288,280,242,251,243,244,244,292,243,243,292,251,291,243,283,291,243,292,
245,293,285,295,249,254,251,298,250,297,256,250,250,298,297,251,292,298,254,255,258,255,254,259,254,258,259,302,254,258,
299,254,302,258,255,259,261,262,256,300,261,256,256,297,301,256,301,300,259,303,258,302,258,303,263,261,260,304,260,261,
264,261,263,300,305,261,305,304,261,274,268,267,274,267,273,268,269,274,308,269,268,274,268,306,274,314,268,307,308,268,
314,307,268,308,270,269,275,308,269,315,275,269,269,308,315,270,309,271,308,309,270,276,271,272,277,272,271,272,271,311,
276,277,271,310,271,309,310,311,271,277,276,272,272,311,277,277,317,272,274,273,281,274,273,314,280,281,273,313,273,280,
313,314,273,274,306,314,314,307,274,315,308,275,277,311,317,278,279,285,285,279,286,279,326,286,319,326,279,281,280,288,
280,281,289,280,281,320,280,289,288,313,280,320,289,281,288,328,281,289,281,321,320,281,328,321,282,290,283,283,323,282,
290,282,322,322,282,323,330,322,282,290,291,283,326,285,286,326,325,285,294,288,287,289,288,327,294,295,288,335,288,295,
288,335,327,328,289,327,330,290,322,330,338,290,335,295,299,339,295,299,335,295,339,297,296,300,296,297,301,338,296,297,
300,296,301,300,296,342,296,338,342,300,301,297,339,299,302,300,342,305,343,339,302,302,344,343,344,303,304,304,345,344,
342,346,305,345,305,346,314,306,313,308,314,307,307,308,315,315,307,314,308,314,315,353,308,315,347,308,353,310,309,349,
349,309,348,316,311,310,310,316,349,310,316,355,349,310,355,311,316,317,350,311,317,317,318,312,352,314,313,313,320,359,
352,313,351,351,313,359,352,315,314,315,352,353,317,316,355,349,316,355,356,317,318,318,317,357,356,350,317,317,355,356,
356,357,317,319,318,358,318,357,356,357,358,318,326,319,365,358,365,319,359,320,321,321,328,367,321,360,359,360,321,367,
362,322,323,322,369,330,361,322,362,322,361,369,324,323,331,324,362,323,324,325,332,332,324,331,363,324,332,324,363,362,
332,325,333,334,326,373,373,326,365,327,336,328,336,327,335,328,336,329,328,329,368,368,367,328,329,330,369,329,336,337,
367,329,368,369,368,329,333,371,332,332,372,333,371,363,332,373,333,334,333,372,371,333,373,372,339,336,335,336,341,337,
374,336,337,340,336,339,336,340,341,338,337,342,337,341,342,340,339,344,339,343,344,340,341,377,377,340,344,342,341,346,
346,341,345,341,377,345,341,378,377,345,377,344,348,347,354,354,347,353,348,354,349,349,348,382,354,382,348,348,379,382,
349,350,355,349,356,350,349,354,355,355,356,349,355,349,382,355,350,356,352,351,360,360,351,359,353,380,352,381,353,352,
386,352,360,381,352,380,352,386,380,381,354,353,355,354,361,383,354,355,388,361,354,381,382,354,383,382,354,354,382,388,
356,355,383,362,355,361,355,362,383,355,389,362,355,382,383,383,355,389,357,356,363,384,356,383,358,357,365,363,364,357,
357,364,365,392,360,367,386,360,392,361,362,370,362,388,361,362,361,389,361,370,369,382,361,388,388,389,361,363,390,362,
389,370,362,362,389,383,362,389,388,390,389,362,363,372,364,363,371,372,363,384,390,365,364,372,373,365,372,392,367,366,
366,391,392,367,368,374,367,374,396,392,367,396,369,376,368,374,368,375,375,368,376,395,369,370,369,395,394,370,389,395,
375,397,374,396,374,397,381,380,387,386,387,380,390,384,383,390,383,389,386,385,392,399,387,386,398,399,386,388,387,394,
393,394,387,401,393,387,387,399,401,388,395,389,388,394,395,392,396,393,393,401,392,401,400,392,396,397,393,402,416,404,
403,404,407,419,404,403,403,407,406,418,403,406,418,419,403,408,404,405,419,405,404,408,407,404,419,404,416,420,408,405,
419,420,405,407,424,406,424,418,406,407,408,420,420,425,407,407,425,424,409,427,433,410,411,414,438,410,411,414,437,410,
442,410,414,437,438,410,412,438,411,414,411,415,415,411,438,439,412,413,413,440,439,443,414,415,437,414,442,442,414,443,
438,443,415,417,418,424,417,454,418,417,424,423,460,417,423,454,417,453,417,460,453,454,419,418,424,461,418,461,454,418,
419,455,420,455,419,454,421,427,420,420,456,421,425,420,426,420,427,426,455,456,420,421,457,427,421,456,457,422,458,428,
465,422,428,458,422,465,423,424,430,423,460,424,429,423,430,460,423,429,424,425,431,430,424,431,460,461,424,425,426,431,
431,426,432,464,428,427,427,457,464,428,458,465,428,464,465,429,430,467,467,460,429,469,430,434,430,468,467,469,468,430,
436,472,435,435,472,471,473,436,437,436,471,472,472,436,473,438,437,443,437,442,443,479,437,442,473,437,479,438,474,443,
440,439,475,439,444,475,441,477,440,440,475,476,476,440,477,480,443,474,475,444,481,446,447,445,446,445,488,447,488,445,
492,448,446,446,488,489,489,492,446,448,491,447,491,447,488,491,448,492,450,453,449,449,494,450,493,449,453,494,449,493,
453,450,454,450,494,454,451,452,496,495,496,451,454,453,460,453,454,461,454,453,499,500,453,454,453,461,460,460,499,453,
499,493,453,500,499,453,455,454,501,460,461,454,454,494,500,454,499,500,500,501,454,456,455,463,463,455,462,462,455,507,
501,507,455,457,456,502,457,458,464,457,502,503,464,458,465,467,459,460,460,459,505,466,459,467,459,466,504,459,504,505,
499,460,505,508,463,462,507,508,462,509,466,467,509,504,466,468,511,467,467,510,509,510,467,511,511,468,469,513,469,470,
469,510,511,512,510,469,469,513,512,470,514,513,515,471,472,479,472,473,472,515,473,478,472,479,472,478,520,472,520,515,
516,473,515,474,475,518,517,474,518,475,518,476,476,519,475,475,519,518,519,476,518,479,483,478,482,478,483,525,478,482,
520,478,525,482,483,525,526,482,483,525,482,526,483,484,527,483,486,526,483,531,486,526,525,483,483,526,531,483,527,532,
532,531,483,489,485,486,485,531,486,489,488,485,535,485,488,530,531,485,535,530,485,536,489,486,531,526,486,530,486,531,
531,536,486,490,487,488,487,490,534,490,488,491,489,536,492,490,491,539,534,490,538,490,539,538,496,491,492,495,494,491,
544,491,494,491,496,495,544,539,491,492,540,496,492,536,540,494,493,499,495,544,494,499,500,494,543,494,544,495,496,545,
501,495,544,544,495,545,503,496,497,545,497,496,502,496,503,551,496,502,545,496,540,545,496,551,497,545,546,548,498,547,
500,499,548,505,552,499,548,499,552,549,501,500,500,548,549,501,502,508,502,501,550,508,507,501,550,501,544,549,550,501,
502,550,551,504,510,505,510,504,509,511,506,505,505,506,552,511,505,510,553,506,511,553,552,506,554,511,510,510,512,554,
511,554,553,512,513,555,554,512,555,513,556,555,515,559,516,558,515,520,558,559,515,518,519,521,518,560,519,521,519,522,
565,522,519,519,560,561,519,561,565,569,520,525,564,558,520,564,520,569,522,528,521,523,522,565,566,529,523,566,523,565,
568,525,524,569,524,525,568,524,569,526,525,530,525,526,531,525,531,530,569,525,530,569,525,568,531,526,530,571,529,566,
572,569,530,575,580,533,534,539,535,534,538,539,536,537,541,536,541,540,539,543,538,544,539,538,543,539,544,540,541,546,
540,546,545,583,584,542,550,543,544,549,543,550,544,545,550,550,545,551,549,548,553,553,548,552,552,553,554,558,563,557,
563,592,557,597,557,563,592,557,597,558,564,563,594,560,561,561,560,595,594,595,560,561,600,565,561,595,594,561,595,600,
567,562,563,563,562,597,602,562,567,597,562,596,596,562,602,564,563,568,563,568,567,603,568,563,563,597,592,597,603,563,
569,564,568,564,569,598,600,566,565,601,571,566,566,600,601,602,567,568,568,603,602,569,572,604,604,598,569,607,570,574,
613,574,570,570,607,613,571,615,576,609,571,601,571,608,609,571,609,615,611,572,573,610,604,572,611,610,572,573,577,616,
611,573,616,613,575,574,575,614,574,607,574,613,614,574,613,575,576,580,576,614,575,576,575,615,614,575,613,615,575,614,
580,576,581,576,620,581,614,576,615,576,615,620,579,578,617,618,579,578,618,617,578,578,617,621,579,580,583,583,582,579,
579,582,622,618,579,617,618,579,622,580,581,620,580,619,583,580,620,619,582,583,622,623,584,583,583,619,623,622,583,623,
585,584,586,584,585,587,584,626,586,624,584,623,584,624,626,587,585,586,588,587,589,590,588,589,596,591,592,628,592,591,
628,591,596,596,592,597,597,592,629,592,628,629,630,594,593,594,595,599,631,595,594,595,632,594,599,594,631,594,630,631,
631,594,632,595,599,600,632,600,595,595,631,632,597,596,602,597,633,596,628,596,633,597,602,603,597,629,634,634,633,597,
599,637,600,637,599,631,638,637,599,609,601,600,609,600,608,608,600,638,600,632,638,600,637,638,605,611,606,639,606,605,
607,606,612,641,606,607,612,606,611,639,640,606,606,641,640,606,640,643,608,607,614,608,641,607,613,607,612,614,607,613,
609,608,615,608,614,615,642,608,638,608,642,641,611,617,612,617,611,616,613,612,617,614,613,618,617,618,613,615,614,619,
646,614,618,614,644,619,644,614,646,620,615,619,618,622,619,618,619,646,646,645,618,619,622,623,619,644,646,650,624,623,
624,625,626,625,624,627,648,625,624,648,624,650,627,626,625,627,625,652,649,625,648,652,625,649,634,629,628,628,633,634,
631,630,636,637,631,636,635,640,636,640,635,639,641,637,636,637,636,653,653,636,640,638,637,641,641,637,656,653,654,637,
637,654,656,642,638,641,640,641,643,655,640,641,655,653,640,641,656,655,645,646,644,648,647,650,648,651,647,647,651,650,
657,650,647,649,648,652,651,648,650,652,648,651,650,659,651,650,657,658,650,658,659,654,653,656,656,653,655,668,660,661,
661,673,668,679,666,662,662,674,675,674,679,662,680,663,675,664,678,677,678,665,666,666,679,678,672,694,667,667,694,690,
670,669,692,691,692,669,672,671,694,671,693,694,674,675,680,679,674,680,676,675,696,682,700,681,681,700,699,683,701,682,
700,682,701,703,685,684,704,684,685,703,684,704,685,705,686,704,685,703,705,704,685,686,705,687,688,687,707,705,706,687,
706,707,687,688,707,706,690,693,689,690,693,694,692,696,691,695,696,691,698,736,697,735,697,736,702,735,740,702,740,739,
704,703,741,705,704,709,743,705,704,704,742,743,706,705,744,710,705,709,743,744,705,707,744,706,745,707,706,745,706,744,
713,707,708,707,713,712,707,745,744,713,708,750,746,750,708,748,710,711,710,748,747,713,714,712,715,713,712,749,712,713,
714,715,712,753,712,714,749,712,753,714,713,715,750,749,713,714,718,717,753,714,717,753,718,714,757,718,715,754,757,715,
716,717,720,717,716,721,755,717,716,720,721,716,717,718,722,720,717,721,758,717,720,721,717,722,753,717,756,756,717,755,
758,755,717,757,722,718,718,753,757,723,719,724,758,720,721,758,759,720,759,721,722,721,759,758,757,760,722,722,760,759,
725,727,765,726,729,727,728,729,726,726,764,728,728,727,729,765,727,728,764,765,728,731,770,730,730,770,735,731,771,770,
733,732,737,737,738,733,735,734,740,734,739,740,772,735,770,743,775,744,743,774,775,775,745,744,777,748,744,744,775,777,
746,745,750,750,745,749,775,776,745,747,748,752,747,752,751,748,777,752,753,778,749,752,753,756,781,753,752,752,753,782,
752,756,781,777,781,752,781,752,782,782,754,753,783,753,754,757,753,756,782,756,753,782,778,753,781,782,753,782,753,783,
782,753,787,782,783,754,755,786,756,787,755,756,792,755,758,786,787,755,786,755,792,787,757,756,756,786,781,756,782,787,
786,756,787,756,793,787,788,760,757,788,757,787,792,758,759,759,760,794,793,792,759,794,793,759,794,760,788,762,765,761,
765,764,761,805,762,765,765,762,811,762,805,811,763,766,806,812,763,766,806,812,763,810,764,804,811,805,765,806,766,812,
767,818,768,771,768,827,823,768,818,770,825,769,828,769,825,770,771,773,772,770,773,770,772,826,770,826,825,774,831,775,
775,776,777,833,776,775,832,775,831,832,833,775,777,776,778,777,778,782,781,777,782,783,782,778,780,783,779,780,784,783,
782,783,787,783,782,788,789,783,784,783,788,787,788,783,789,839,789,784,839,784,836,792,785,786,791,785,792,788,787,794,
837,787,788,794,787,793,793,787,842,787,837,842,789,839,788,788,838,837,788,839,838,838,788,843,845,840,790,792,793,798,
798,797,792,793,794,798,799,794,793,798,799,793,793,847,798,793,842,847,799,798,794,795,796,803,847,799,798,807,799,800,
799,849,800,799,848,847,808,800,801,808,807,800,800,849,807,850,844,802,805,806,811,805,806,812,806,812,811,807,808,814,
807,851,808,807,814,813,807,849,851,808,809,815,809,808,852,808,815,814,808,851,852,809,853,815,853,809,852,813,812,819,
819,812,818,813,814,820,857,813,814,819,813,820,857,856,813,815,853,858,859,860,816,861,818,817,822,818,823,862,818,861,
868,818,862,866,865,821,827,824,823,824,823,868,868,869,824,826,828,825,878,830,829,878,829,877,831,830,879,830,878,879,
831,879,832,832,880,833,880,832,879,833,880,881,834,835,883,834,883,882,835,878,883,838,842,837,843,842,838,840,845,841,
841,845,846,891,841,846,895,846,841,841,891,895,844,850,897,844,897,893,895,891,846,849,852,851,855,854,899,858,857,863,
863,864,858,861,868,862,868,861,867,866,908,865,865,908,907,868,867,872,871,872,867,912,908,870,873,874,915,914,873,915,
916,875,876,917,876,875,916,917,875,876,917,916,878,877,883,883,877,882,878,919,879,918,878,883,918,919,878,879,919,880,
920,879,880,879,920,919,880,919,920,884,883,886,922,883,884,918,883,921,921,883,922,884,885,887,885,884,888,887,884,886,
887,888,884,884,887,922,887,885,888,887,886,890,889,890,886,888,924,887,887,924,922,925,924,888,892,891,895,896,892,895,
898,893,894,894,893,926,893,898,897,893,897,930,926,893,930,897,898,931,931,930,897,901,904,900,904,934,900,940,900,904,
901,902,935,904,901,905,941,905,901,935,941,901,942,906,902,902,936,935,902,942,936,904,903,910,910,903,909,945,909,903,
904,911,905,905,940,904,904,910,911,934,904,940,905,941,940,942,936,906,913,914,948,949,915,916,918,921,919,922,920,919,
922,919,921,923,920,922,951,928,927,951,927,950,933,929,954,952,929,954,950,932,953,942,936,937,943,942,937,939,938,944,
945,939,944,946,963,947,963,964,947,969,965,953,955,967,957,959,958,956,973,962,960,975,961,962,974,961,975,962,975,973,
966,965,969,966,969,970,976,968,971,971,978,976,973,972,974,973,974,975,977,976,978,979,977,978,981,983,980,991,980,983,
991,987,980,985,981,982,984,983,981,984,981,985,993,982,988,992,991,984,991,986,987,986,991,990,987,999,991,987,997,999,
989,995,994,999,990,991,990,999,998,992,1000,991,991,999,997,999,991,1000,1001,1000,992,997,998,996,997,996,999,997,1004,996,
998,999,996,998,1004,996,998,997,999,999,1009,998,1004,998,1008,1009,1008,998,1009,999,1000,1000,1010,1003,1010,1009,1000,1003,1002,1013,
1002,1012,1013,1010,1013,1003,1013,1016,1003,1009,1018,1005,1006,1010,1007,1011,1006,1007,1010,1006,1011,1010,1012,1009,1012,1026,1009,1009,1026,1018,
1010,1011,1014,1013,1012,1010,1010,1014,1013,1012,1013,1015,1030,1012,1013,1029,1026,1012,1029,1012,1028,1030,1029,1012,1013,1016,1015,1017,1018,1025,
1017,1025,1026,1018,1026,1025,1031,1018,1026,1019,1032,1027,1020,1021,1034,1034,1033,1020,1036,1022,1035,1023,1024,1036,1037,1036,1024,1025,1026,1029,
1027,1038,1026,1029,1026,1038,1029,1040,1026,1026,1038,1031,1026,1040,1038,1039,1027,1032,1039,1038,1027,1029,1038,1040,1038,1032,1031,1032,1038,1039,
1041,1043,1042,1044,1045,1049,1049,1048,1044,1052,1046,1047,1053,1052,1047,1050,1051,1056,1059,1055,1054,1059,1061,1055,1057,1064,1060,1062,1064,1057,
1062,1058,1063,1062,1063,1064,1063,1064,1065,1072,1067,1066,1070,1076,1068,1076,1073,1068,1071,1069,1072,1069,1078,1072,1075,1078,1069,1072,1078,1071,
1074,1078,1075,1075,1082,1074,1077,1078,1074,1086,1077,1074,1082,1086,1074,1075,1078,1077,1085,1080,1079,1085,1079,1084,1087,1081,1082,1083,1088,1082,
1092,1083,1082,1082,1088,1087,1082,1097,1087,1093,1088,1083,1092,1093,1083,1087,1096,1086,1088,1098,1087,1087,1097,1096,1098,1097,1087,1093,1098,1088,
1090,1101,1089,1101,1090,1102,1092,1091,1096,1098,1093,1092,1092,1097,1096,1107,1092,1097,1107,1103,1092,1104,1098,1093,1105,1094,1099,1096,1095,1100,
1096,1101,1095,1101,1100,1095,1097,1096,1102,1107,1097,1096,1101,1096,1100,1101,1102,1096,1106,1107,1096,1098,1107,1097,1108,1098,1104,1098,1108,1107,
1099,1109,1105,1104,1103,1107,1104,1111,1103,1111,1110,1103,1108,1104,1107,1112,1117,1113,1122,1113,1117,1114,1123,1115,1115,1124,1114,1123,1114,1124,
1115,1123,1124,1116,1121,1129,1122,1117,1118,1117,1118,1130,1119,1124,1118,1123,1118,1122,1123,1118,1124,1130,1118,1131,1119,1137,1124,1119,1132,1137,
1138,1125,1120,1138,1120,1133,1122,1121,1134,1135,1121,1122,1121,1134,1129,1121,1135,1134,1123,1126,1122,1122,1123,1127,1123,1122,1136,1126,1139,1122,
1122,1134,1135,1122,1135,1136,1122,1139,1135,1123,1124,1127,1137,1124,1123,1126,1123,1127,1136,1123,1127,1127,1123,1140,1137,1123,1136,1140,1123,1136,
1127,1124,1140,1140,1124,1141,1126,1127,1140,1139,1126,1140,1128,1140,1127,1128,1127,1141,1136,1127,1140,1141,1127,1140,1141,1128,1140,1135,1130,1131,
1139,1135,1136,1136,1139,1140,1137,1138,1145,1141,1137,1145,1145,1138,1146,1141,1148,1140,1147,1140,1148,1145,1148,1141,1143,1142,1144,1143,1149,1142,
1143,1144,1145,1154,1150,1151,1153,1150,1154,1157,1155,1152,1159,1153,1154,1153,1159,1158,1159,1154,1155,1156,1159,1154,1160,1155,1157,1160,1159,1155,
1162,1159,1156,1157,1167,1160,1167,1157,1164,1168,1161,1158,1165,1168,1158,1159,1160,1166,1166,1160,1167,1161,1162,1168,1161,1169,1162,1169,1161,1168,
1162,1169,1168,1163,1167,1164,1166,1167,1163,1163,1170,1166,1165,1169,1166,1166,1172,1169,1170,1172,1166,1169,1172,1174,1170,1171,1172,1170,1173,1171,
1176,1170,1171,1170,1172,1173,1173,1172,1171,1177,1176,1171,1172,1174,1173,1173,1175,1172,1173,1172,1178,1175,1174,1172,1179,1172,1175,1179,1178,1172,
1175,1173,1174,1179,1175,1173,1178,1179,1173,1184,1180,1181,1183,1180,1184,1187,1182,1183,1183,1182,1190,1191,1182,1183,1186,1182,1187,1186,1190,1182,
1190,1182,1191,1184,1192,1183,1191,1183,1187,1187,1183,1198,1183,1190,1191,1192,1191,1183,1198,1183,1191,1184,1185,1192,1193,1185,1184,1184,1188,1199,
1184,1192,1193,1184,1199,1192,1189,1185,1193,1189,1200,1185,1185,1200,1193,1198,1186,1187,1186,1197,1190,1197,1186,1198,1191,1187,1198,1193,1200,1189,
1190,1197,1191,1191,1197,1198,1192,1193,1200,1199,1192,1200,1206,1200,1193,1201,1212,1194,1194,1212,1207,1208,1195,1196,1196,1203,1209,1208,1196,1209,
1206,1211,1200,1200,1211,1210,1213,1201,1202,1212,1201,1213,1202,1213,1217,1203,1214,1209,1218,1204,1205,1210,1219,1205,1219,1218,1205,1207,1212,1211,
1209,1214,1208,1214,1213,1208,1210,1211,1224,1210,1224,1219,1225,1211,1215,1211,1225,1224,1215,1212,1216,1215,1216,1230,1225,1215,1229,1229,1215,1230,
1219,1223,1218,1218,1232,1219,1233,1218,1219,1218,1223,1232,1232,1218,1233,1219,1234,1220,1224,1223,1219,1219,1232,1233,1234,1219,1233,1221,1227,1222,
1222,1227,1228,1237,1232,1223,1239,1224,1225,1239,1238,1224,1229,1226,1225,1239,1225,1226,1234,1225,1239,1226,1231,1227,1226,1229,1230,1231,1226,1230,
1239,1226,1240,1237,1233,1232,1234,1233,1239,1237,1238,1233,1238,1239,1233,1239,1235,1234,1240,1235,1239,1236,1241,1240,1242,1243,1247,1247,1246,1242,
1246,1252,1242,1252,1250,1242,1245,1248,1244,1247,1253,1246,1253,1252,1246,1254,1249,1248,1252,1251,1250,1259,1250,1252,1258,1250,1259,1253,1251,1252,
1253,1256,1252,1252,1256,1255,1262,1252,1255,1262,1259,1252,1261,1253,1254,1261,1260,1253,1262,1255,1256,1263,1262,1256,1266,1257,1258,1258,1259,1267,
1258,1270,1259,1267,1266,1258,1267,1270,1258,1262,1260,1259,1260,1270,1259,1270,1267,1259,1261,1264,1260,1260,1262,1263,1263,1260,1264,1263,1271,1260,
1271,1270,1260,1264,1273,1263,1273,1271,1263,1274,1273,1264,1265,1275,1266,1276,1265,1266,1265,1276,1275,1266,1267,1277,1275,1276,1266,1277,1276,1266,
1268,1267,1271,1267,1268,1278,1267,1270,1271,1267,1270,1276,1267,1277,1270,1276,1277,1267,1278,1277,1267,1271,1269,1268,1268,1270,1271,1271,1268,1282,
1282,1268,1278,1271,1272,1269,1272,1269,1279,1281,1276,1270,1277,1281,1270,1281,1280,1270,1273,1272,1271,1274,1272,1273,1283,1272,1279,1276,1280,1277,
1276,1277,1281,1276,1284,1277,1285,1276,1277,1280,1276,1281,1276,1285,1284,1281,1277,1278,1278,1277,1282,1286,1277,1278,1277,1280,1281,1282,1277,1281,
1285,1277,1286,1281,1278,1282,1288,1289,1287,1289,1288,1290,1292,1296,1291,1291,1296,1295,1292,1293,1297,1297,1296,1292,1306,1294,1295,1299,1305,1294,
1299,1294,1312,1306,1305,1294,1305,1312,1294,1306,1295,1296,1301,1297,1296,1297,1302,1296,1308,1296,1297,1296,1302,1301,1306,1296,1307,1307,1296,1308,
1298,1309,1297,1301,1302,1297,1297,1309,1308,1299,1300,1313,1312,1305,1299,1313,1299,1312,1304,1303,1310,1304,1303,1311,1303,1311,1310,1303,1319,1310,
1324,1303,1310,1319,1303,1324,1304,1305,1320,1311,1304,1310,1311,1304,1320,1305,1306,1312,1313,1306,1305,1305,1306,1321,1312,1313,1305,1312,1305,1321,
1312,1326,1305,1320,1305,1321,1326,1321,1305,1306,1307,1313,1306,1313,1312,1306,1313,1322,1306,1322,1321,1314,1313,1307,1314,1307,1328,1328,1307,1323,
1308,1315,1314,1310,1311,1324,1324,1316,1310,1324,1310,1319,1317,1311,1325,1317,1330,1311,1320,1325,1311,1324,1311,1325,1325,1311,1330,1321,1326,1312,
1313,1314,1328,1327,1322,1313,1313,1328,1327,1316,1324,1329,1318,1330,1317,1331,1318,1317,1317,1325,1326,1325,1317,1330,1331,1317,1326,1326,1331,1318,
1318,1331,1330,1324,1336,1319,1319,1336,1332,1320,1321,1325,1322,1321,1326,1327,1321,1322,1321,1322,1333,1321,1326,1325,1321,1327,1326,1326,1321,1337,
1337,1321,1333,1328,1323,1322,1323,1335,1322,1326,1327,1322,1322,1327,1328,1322,1335,1334,1325,1329,1324,1336,1324,1329,1330,1329,1325,1337,1326,1327,
1338,1327,1326,1341,1331,1326,1338,1326,1337,1341,1326,1337,1327,1338,1337,1329,1330,1339,1336,1329,1339,1330,1331,1340,1331,1341,1340,1334,1335,1342,
1341,1338,1337,1337,1346,1341,1346,1337,1344,1344,1343,1346,1343,1345,1346,1348,1346,1347,
};
static const unsigned char JAMUR_W[] = {
161,65,7,189,78,8,213,105,12,163,73,15,144,59,6,121,58,31,64,26,15,88,37,12,41,24,22,38,22,19,
88,34,7,80,35,11,50,22,10,50,22,10,46,47,52,51,39,36,50,26,19,56,56,61,50,51,56,51,53,58,
55,55,60,47,33,31,59,26,10,48,22,12,174,67,10,92,27,4,96,30,6,40,41,44,130,77,55,64,25,7,
129,44,4,30,32,36,78,37,20,51,43,41,61,62,65,61,62,65,40,17,10,31,16,11,211,103,9,220,122,22,
210,102,11,87,50,43,104,59,49,159,56,5,143,46,4,124,65,41,121,51,18,143,55,7,214,112,50,136,54,12,
195,95,43,136,57,12,240,170,71,222,128,59,224,130,61,216,119,39,238,161,66,228,136,62,238,167,68,221,126,57,
245,190,94,213,114,38,223,128,48,103,56,45,79,59,56,93,53,45,84,59,54,190,94,40,182,87,41,236,166,68,
231,144,60,229,147,57,236,161,68,236,162,62,227,134,43,231,152,65,229,142,58,238,164,65,237,162,68,232,150,64,
234,161,69,208,115,48,237,168,75,241,174,77,231,148,64,233,155,67,208,112,45,224,136,55,226,137,45,216,119,45,
218,122,48,219,121,53,225,134,60,241,177,79,221,124,35,205,99,12,237,166,66,233,150,50,238,164,64,217,125,48,
116,49,8,229,141,49,219,138,47,110,48,12,211,114,43,218,121,41,205,101,17,221,126,29,224,132,56,230,147,41,
205,122,57,207,105,45,211,101,15,198,100,47,161,75,35,204,96,13,200,96,38,231,150,50,192,87,31,194,89,31,
228,138,63,197,93,39,231,149,43,232,151,48,219,124,57,227,136,61,220,127,58,237,161,73,179,85,44,191,94,47,
188,92,48,230,152,68,123,61,44,185,92,50,230,147,62,166,78,34,123,62,45,200,96,39,193,92,39,191,94,46,
209,112,50,221,129,57,220,127,60,226,140,61,232,154,54,224,136,40,183,73,7,180,68,7,100,31,4,149,69,38,
175,76,8,224,126,39,227,136,35,169,79,40,137,60,13,210,102,14,214,103,14,136,50,4,208,100,11,97,31,4,
219,123,20,161,56,6,168,78,39,160,73,35,188,84,9,206,97,12,164,68,10,215,113,22,156,53,6,192,86,17,
228,146,52,229,142,50,198,89,20,140,66,36,151,70,34,175,80,36,107,43,17,226,126,32,203,103,47,175,76,15,
166,76,32,205,105,49,184,90,37,152,68,32,116,54,28,138,66,36,112,38,4,105,38,5,55,25,12,78,40,24,
55,23,12,217,120,16,221,119,17,218,118,15,228,141,26,225,146,35,146,47,6,226,143,31,197,90,12,109,59,45,
92,56,46,162,61,5,158,59,4,67,51,49,64,49,49,64,34,26,64,34,25,190,99,33,125,57,31,118,55,32,
123,46,6,200,102,35,140,54,6,98,61,42,103,63,43,34,16,10,91,38,7,67,28,15,56,53,56,32,16,12,
31,16,14,45,20,10,59,26,9,40,18,11,41,17,10,57,22,6,93,37,14,91,36,9,162,68,8,68,40,29,
162,71,10,59,47,46,57,46,43,139,59,11,160,63,7,114,62,42,149,63,17,85,54,47,59,54,54,59,32,25,
60,53,53,59,32,25,91,56,49,91,56,51,46,46,49,23,29,33,27,24,22,32,21,21,34,24,23,33,22,20,
22,15,15,30,19,18,28,16,15,29,18,16,30,21,17,144,70,42,101,32,4,125,40,6,109,43,10,112,43,11,
70,29,9,57,18,1,118,47,11,84,35,15,113,34,4,214,112,17,208,106,19,123,49,12,131,50,2,113,44,9,
108,45,11,228,148,67,222,125,50,220,133,54,233,158,72,235,161,79,120,46,8,87,36,10,141,52,5,68,28,13,
154,58,6,62,27,13,83,35,11,129,42,5,58,21,1,195,88,7,51,20,5,152,59,8,190,73,7,136,46,5,
115,36,5,165,80,45,209,126,65,162,78,43,238,173,83,218,137,67,56,39,37,133,57,17,56,39,36,63,46,43,
86,44,31,78,43,32,75,47,42,132,55,7,74,36,26,52,40,38,53,38,36,55,45,44,59,49,48,52,34,28,
52,35,31,58,49,49,102,51,34,88,52,43,83,52,45,71,50,48,122,50,6,88,52,42,50,41,41,55,45,44,
54,43,43,64,56,55,82,56,49,106,68,51,67,49,45,64,56,55,64,44,42,65,52,51,65,46,43,77,52,47,
67,48,44,75,51,46,65,51,49,22,20,21,23,21,21,19,17,18,24,21,20,25,21,20,20,14,12,19,14,12,
25,17,15,16,16,19,24,17,15,20,14,12,40,17,8,41,16,7,29,17,15,30,17,13,32,18,13,30,17,15,
53,24,11,21,16,13,19,15,12,19,15,12,20,15,12,26,16,14,20,15,12,25,15,12,39,20,14,30,17,13,
167,76,31,158,72,31,97,37,6,89,34,8,134,44,5,126,42,6,48,21,13,139,50,5,131,37,3,52,23,13,
45,20,13,131,37,3,84,34,9,76,66,64,104,32,5,123,41,4,123,45,5,106,30,4,127,46,5,147,54,5,
215,105,10,192,79,11,215,105,10,192,80,13,117,57,34,157,62,6,119,58,37,168,75,17,117,57,34,128,38,4,
130,38,4,89,44,30,133,40,4,98,45,27,205,88,7,148,54,5,138,48,4,175,69,7,99,33,4,138,48,4,
213,101,8,95,42,12,133,58,13,54,34,28,126,50,8,138,54,6,92,55,46,59,45,43,56,46,44,231,152,68,
229,147,65,115,58,43,49,30,28,69,35,21,54,34,29,65,33,21,189,94,44,193,98,45,61,41,36,178,88,45,
60,41,37,73,37,21,178,87,44,106,34,6,95,31,6,141,61,11,117,43,6,137,51,7,170,62,7,131,49,7,
147,57,7,31,15,10,93,27,4,65,17,2,78,25,4,36,16,9,31,16,10,59,19,5,36,21,16,30,15,10,
29,14,10,35,16,10,29,15,10,39,17,8,41,19,10,123,40,5,48,21,11,160,64,8,45,22,11,122,40,5,
166,65,7,156,57,6,181,70,7,104,32,4,33,15,8,54,38,33,55,38,33,137,55,12,166,71,9,204,100,15,
174,74,12,211,110,14,175,68,5,110,36,5,204,99,13,210,101,12,218,117,18,214,104,11,47,19,7,36,17,10,
90,28,3,39,19,11,86,27,3,48,19,6,95,59,51,86,51,39,165,72,10,185,72,6,167,74,10,161,67,9,
167,72,9,200,88,8,83,26,3,62,21,1,66,50,48,71,52,50,67,50,50,53,22,8,50,20,8,39,20,13,
43,19,12,62,23,3,61,22,4,46,21,12,132,61,22,66,42,37,152,69,24,74,51,49,125,64,46,102,59,48,
87,45,33,97,53,44,177,76,11,78,28,4,209,105,12,101,33,6,122,43,6,156,57,10,136,43,8,107,33,4,
144,49,4,34,14,7,29,15,10,30,14,9,43,17,9,40,16,8,40,18,9,89,27,3,164,63,7,182,70,6,
194,81,8,180,83,35,108,32,5,103,31,3,41,18,9,29,15,10,167,56,5,193,76,7,38,18,10,52,21,9,
177,64,7,169,69,9,164,57,6,160,65,8,170,67,6,149,66,14,68,24,4,190,80,8,71,25,3,184,72,8,
42,19,6,52,31,21,48,20,4,47,18,7,75,29,7,118,39,5,187,79,9,74,29,8,151,53,5,131,44,5,
178,82,12,172,74,14,185,82,14,138,47,4,114,43,9,57,24,10,115,47,17,126,45,5,136,47,3,55,23,10,
101,37,8,136,47,3,188,92,42,109,60,37,165,65,8,209,110,42,189,94,44,208,108,43,96,40,11,59,24,8,
37,19,12,90,38,14,61,25,8,87,29,4,78,28,7,144,60,17,140,60,20,57,32,24,61,33,25,75,36,21,
70,36,21,66,34,21,60,33,23,55,31,24,140,49,10,109,31,5,50,17,6,122,41,9,134,43,5,113,42,14,
49,21,9,49,18,5,53,19,4,55,20,5,120,37,5,42,18,8,198,80,10,174,64,7,186,72,7,158,56,5,
192,83,10,190,78,9,204,95,16,112,54,27,103,32,4,179,71,6,167,64,8,105,53,30,150,53,7,172,65,6,
199,86,9,95,30,4,121,39,4,54,23,10,86,26,4,52,20,7,87,27,4,199,88,8,162,70,11,88,25,4,
160,68,12,134,50,5,109,40,5,54,22,8,49,21,6,89,32,5,46,34,30,180,74,9,76,28,3,157,56,5,
167,65,5,137,45,5,50,21,6,146,51,4,166,76,29,155,72,31,171,69,8,219,120,37,213,112,31,182,80,6,
171,67,9,131,52,12,170,66,6,183,73,6,152,53,5,115,43,9,155,58,8,130,47,3,111,38,3,185,74,5,
151,54,5,162,58,5,194,78,8,208,93,8,148,48,4,122,39,4,114,43,4,229,136,25,232,142,28,169,61,6,
178,66,5,200,85,7,200,84,7,164,60,5,194,87,14,184,77,12,158,58,4,154,64,11,186,79,11,212,120,51,
198,96,35,197,92,27,204,102,36,170,72,20,184,84,20,157,68,31,160,66,22,161,70,33,210,117,50,155,67,29,
156,66,26,206,116,50,152,67,26,164,72,31,163,72,33,210,120,53,210,106,17,49,46,47,59,35,27,48,46,48,
55,54,57,90,51,38,54,49,49,48,46,48,42,42,44,51,50,52,50,49,52,52,50,52,48,46,47,55,53,56,
46,44,46,205,111,51,232,154,59,198,101,49,204,113,53,207,112,41,177,87,44,221,126,18,228,140,48,228,140,49,
216,116,22,219,122,17,164,76,30,156,64,5,176,76,30,150,69,33,174,108,39,93,45,30,125,51,12,157,67,9,
173,71,6,167,68,7,204,102,28,213,115,31,196,92,28,184,81,15,235,168,78,242,181,78,218,121,32,202,104,46,
208,104,39,188,79,15,107,53,34,133,54,12,192,79,8,191,92,44,185,81,16,167,80,45,196,100,48,171,81,45,
130,69,47,130,69,47,86,43,28,138,79,60,149,64,10,46,41,40,46,42,41,135,62,27,143,65,20,39,37,38,
117,57,32,59,49,50,67,51,49,146,71,29,72,53,49,42,41,41,45,45,48,56,53,55,53,50,53,57,51,54,
47,46,51,73,49,47,49,48,53,53,45,45,52,45,47,59,48,48,216,113,25,141,60,12,190,81,11,167,74,11,
202,99,14,205,94,5,54,30,24,51,29,24,194,100,41,237,162,66,229,144,46,151,66,19,235,157,67,229,141,38,
191,81,10,144,62,23,199,91,8,199,104,41,195,88,9,228,141,40,202,95,13,162,58,5,194,85,5,208,99,17,
219,114,17,70,26,6,224,136,32,72,26,6,211,113,22,171,72,18,229,149,40,171,72,18,227,140,45,225,134,33,
232,147,45,124,46,3,113,41,3,237,155,75,228,140,43,183,91,43,214,127,59,178,91,42,157,71,29,68,51,50,
145,68,31,144,68,32,95,52,39,65,50,48,53,40,39,49,37,35,150,63,12,47,37,36,35,32,32,33,30,30,
150,62,10,167,87,43,117,67,42,78,41,32,158,70,22,164,73,25,103,56,36,83,61,53,52,52,58,45,46,51,
46,45,49,47,49,54,48,48,52,43,44,48,48,49,54,44,45,50,47,48,53,47,49,54,45,46,50,47,49,54,
48,51,56,35,36,40,31,32,36,43,40,40,32,33,37,31,32,36,35,34,36,29,29,31,43,44,49,43,45,51,
28,28,31,77,48,45,50,50,52,98,63,55,37,30,30,45,42,44,51,48,52,46,45,47,167,73,11,40,24,23,
38,24,22,164,71,10,35,23,21,53,26,17,38,31,31,185,86,21,37,22,17,190,89,23,37,21,17,114,44,6,
73,38,22,107,42,7,67,30,15,36,21,17,71,31,14,48,27,20,46,23,15,67,31,19,34,20,17,192,94,43,
176,70,6,193,89,8,226,137,34,72,29,11,186,77,5,58,27,15,57,28,19,59,26,14,76,43,27,72,29,11,
50,26,20,222,129,40,224,136,47,151,62,14,149,58,7,142,59,15,127,47,6,151,58,7,145,57,6,72,49,42,
134,50,6,59,48,48,67,48,44,57,47,47,204,96,19,42,24,19,188,86,8,85,51,42,183,87,16,71,49,43,
48,42,44,195,95,21,50,43,43,34,35,37,40,26,22,36,36,39,36,34,35,44,43,48,42,42,45,45,44,49,
41,43,47,46,47,51,48,49,53,47,50,55,43,44,49,42,43,48,29,29,32,43,37,37,47,50,55,41,41,43,
30,30,34,45,44,49,48,45,48,49,44,45,33,24,22,36,25,24,37,24,22,37,28,26,37,28,26,30,22,21,
30,21,21,53,42,43,44,23,18,45,24,18,151,56,6,134,50,4,180,79,12,158,75,15,115,44,5,37,38,42,
37,38,42,44,40,37,44,40,37,36,36,40,133,56,10,101,39,11,104,39,7,39,23,18,145,59,10,39,22,17,
47,50,55,33,31,35,42,43,47,32,32,36,44,45,49,49,50,54,42,45,50,50,52,56,37,38,42,50,51,54,
49,50,54,26,26,28,41,37,38,46,38,37,40,36,36,53,54,58,52,53,57,32,32,32,26,26,26,28,28,26,
30,23,20,25,21,19,48,47,52,46,39,39,42,41,44,49,48,53,22,21,22,32,32,31,22,20,21,23,21,22,
23,21,22,34,33,33,32,31,31,31,27,28,29,25,24,46,46,50,36,35,38,47,48,52,37,30,27,47,48,53,
45,44,49,42,42,44,38,36,37,43,42,45,20,17,16,35,22,19,21,18,17,20,14,14,30,21,20,29,19,16,
22,17,15,21,18,17,28,24,22,37,38,41,23,18,17,70,38,22,23,17,15,137,46,4,23,17,17,24,16,14,
190,78,11,125,52,10,124,40,5,131,42,4,144,46,5,202,102,21,203,101,28,219,114,34,27,28,30,24,25,27,
31,32,37,26,27,29,26,27,29,23,24,26,99,33,5,88,44,20,100,38,8,72,26,2,203,91,10,80,26,4,
79,27,4,130,46,5,74,27,6,99,39,10,33,34,36,32,33,35,32,34,38,33,34,36,25,25,27,31,31,33,
103,34,4,191,78,8,144,51,6,37,26,24,37,26,23,235,153,43,90,30,5,116,40,5,29,29,31,30,22,20,
29,22,19,32,23,22,29,30,31,29,21,19,35,27,24,56,30,19,51,33,28,200,93,11,28,22,19,48,34,29,
40,35,34,36,33,33,227,137,29,203,94,11,29,29,31,43,30,25,37,26,20,32,24,23,38,27,21,37,37,37,
30,21,19,37,35,35,31,21,20,41,36,36,19,15,12,23,18,16,20,17,16,44,28,15,36,34,33,115,38,5,
133,42,4,146,50,5,214,107,11,124,41,5,124,40,5,215,108,10,208,99,8,211,105,10,21,22,24,19,20,20,
58,21,8,69,23,4,32,20,19,57,27,14,192,86,10,92,32,6,76,32,12,201,96,8,199,90,10,77,28,7,
190,81,7,218,116,24,32,23,20,202,95,11,44,24,16,181,72,5,78,29,7,42,23,16,45,16,5,51,19,6,
50,19,6,213,104,8,46,23,13,181,75,9,139,44,4,65,21,5,132,43,5,119,43,7,118,42,6,220,153,62,
245,180,76,226,138,56,227,139,53,235,159,66,209,111,50,221,126,57,239,171,75,233,161,71,236,158,50,239,160,53,
180,72,7,153,60,7,229,143,35,234,154,46,241,171,72,235,161,68,185,78,7,222,124,57,219,121,56,230,139,61,
227,136,59,168,92,54,180,91,47,193,101,50,146,73,43,153,79,50,193,98,45,55,55,57,58,59,63,55,52,55,
58,59,64,53,49,51,187,87,10,200,90,9,211,104,15,186,79,6,96,41,16,90,39,19,220,115,38,160,71,28,
189,103,65,86,53,43,90,45,30,133,63,20,207,104,17,89,56,48,217,110,14,178,101,53,136,65,35,167,79,27,
53,48,50,52,48,50,177,97,52,49,47,51,52,51,55,58,51,52,72,53,48,48,49,52,62,56,56,56,57,61,
63,55,55,54,52,54,50,51,55,50,51,56,55,56,60,51,52,57,52,53,58,54,55,59,52,53,57,51,53,57,
37,35,37,54,57,62,45,46,50,54,57,62,51,53,58,53,56,61,53,56,61,50,53,58,49,50,55,45,46,50,
53,56,61,46,47,51,52,52,55,53,52,56,55,58,63,55,58,63,54,54,59,55,57,62,46,47,51,53,54,58,
149,66,24,111,52,21,115,50,19,132,50,6,117,52,20,130,49,10,141,53,7,156,64,15,114,46,13,151,64,19,
85,42,28,81,42,30,203,103,28,200,99,26,129,47,10,197,92,12,197,92,12,169,78,20,66,44,33,101,42,11,
62,49,47,53,51,55,138,61,26,50,50,54,48,49,53,44,43,48,45,44,49,37,38,42,36,36,39,38,38,43,
35,36,40,42,41,46,38,38,43,37,38,42,33,34,37,52,52,56,36,37,41,41,40,45,35,34,39,35,35,37,
36,37,41,41,40,45,45,46,50,45,47,51,48,49,54,48,41,42,46,46,51,51,53,58,34,35,39,38,39,43,
35,35,39,42,41,44,48,48,53,57,53,54,51,52,57,59,54,57,51,52,56,64,56,57,48,48,54,50,27,19,
48,27,20,45,20,10,45,20,9,128,52,6,57,30,24,73,27,10,64,31,22,34,22,19,45,25,19,59,33,24,
118,36,5,152,61,5,130,43,9,140,56,8,115,51,19,155,72,40,177,84,41,163,77,37,148,61,16,160,61,6,
56,45,45,93,51,40,186,77,6,68,41,36,55,45,46,43,42,47,45,42,49,61,31,17,38,38,40,39,39,41,
37,37,42,32,32,36,50,51,56,38,38,42,54,50,50,55,55,60,53,54,59,46,50,55,44,46,50,31,34,37,
40,40,43,38,38,39,33,35,39,33,33,36,49,49,54,40,40,43,48,50,55,38,38,39,27,22,22,43,43,48,
44,45,49,51,51,56,56,54,58,56,55,59,32,28,28,57,39,28,54,52,56,37,25,23,53,45,47,133,60,36,
51,39,37,53,38,38,216,120,48,216,121,48,176,70,7,39,30,29,44,20,13,44,20,12,45,20,12,98,50,36,
212,108,31,99,47,29,170,67,7,215,118,46,157,67,15,211,110,46,208,103,26,213,114,29,156,70,20,54,28,20,
145,80,32,197,100,42,148,60,7,195,100,49,154,64,8,205,101,20,84,36,15,100,40,16,170,72,7,123,38,4,
95,28,3,121,55,20,128,63,37,55,32,22,55,31,22,92,53,46,59,34,29,43,35,34,36,22,16,37,23,20,
159,59,6,88,40,20,196,91,14,81,37,20,63,40,31,37,38,40,49,50,55,36,37,39,37,38,40,23,19,18,
24,20,19,78,28,9,37,31,30,36,28,26,94,29,4,80,27,5,107,36,7,138,55,5,139,60,12,209,107,31,
216,115,34,187,84,6,187,84,6,64,35,27,72,37,26,68,39,32,69,40,34,114,50,14,73,55,53,70,52,49,
55,43,42,48,34,31,47,35,33,50,41,39,32,32,34,32,33,35,21,18,16,28,28,28,19,19,17,32,20,17,
34,21,17,34,21,17,28,19,18,28,26,27,30,25,22,29,29,29,29,25,24,30,20,17,30,25,23,27,25,26,
56,35,19,39,21,14,32,22,19,26,26,26,26,26,26,36,21,17,34,21,17,41,34,34,27,21,21,29,25,25,
143,64,13,156,65,8,175,74,5,179,75,7,160,68,9,183,73,7,198,90,8,50,21,9,45,20,10,80,31,6,
164,61,6,51,22,11,97,36,4,117,44,4,69,51,48,127,47,4,99,64,56,67,22,3,63,22,4,71,25,3,
118,45,5,76,31,6,153,65,6,45,20,11,74,31,7,79,59,55,88,54,47,101,56,45,27,26,24,41,25,20,
28,26,24,29,18,16,60,19,3,74,23,4,33,17,9,27,12,8,58,16,2,87,61,57,90,62,59,77,25,3,
86,27,4,50,26,16,45,24,17,203,93,8,171,64,6,124,40,4,166,73,9,209,101,9,199,96,14,163,64,6,
208,94,7,182,70,6,203,95,7,209,103,8,178,72,10,211,101,11,229,147,31,229,145,30,199,101,49,133,56,21,
153,67,21,241,179,77,187,92,46,213,115,50,227,138,36,138,51,4,61,53,54,58,51,51,95,52,42,94,51,41,
192,93,43,60,50,49,63,51,51,145,61,10,122,60,38,161,67,9,86,52,36,70,28,5,48,22,10,53,22,8,
61,25,7,74,27,3,62,26,8,68,39,30,66,24,4,52,36,32,200,95,11,210,106,17,80,22,2,223,152,77,
156,109,65,178,75,9,218,133,65,37,17,10,57,23,9,66,27,11,36,18,11,173,69,6,130,50,5,37,19,13,
137,60,23,168,62,5,129,53,20,181,112,58,84,39,22,136,51,5,213,115,51,106,44,16,222,135,63,80,29,4,
64,26,7,56,25,13,167,68,9,35,15,9,52,50,55,47,46,50,32,32,34,56,42,38,65,45,41,190,90,37,
36,14,5,185,72,8,155,55,6,152,59,10,160,55,6,37,15,8,46,19,7,177,66,8,199,90,16,173,78,15,
130,49,5,49,50,54,48,49,54,47,21,12,51,20,10,63,20,4,193,93,45,178,84,45,118,65,51,112,64,51,
73,52,48,163,80,49,168,80,47,233,154,50,58,49,49,57,48,48,147,55,6,195,81,7,188,74,7,152,51,4,
41,18,8,28,16,12,43,18,8,43,18,9,54,23,9,103,38,5,37,20,13,37,21,15,53,27,14,55,56,62,
54,55,60,55,56,62,41,40,44,56,57,61,53,54,59,61,30,19,51,52,56,38,22,19,50,52,57,56,57,62,
137,51,6,131,49,5,23,20,19,61,49,44,36,21,17,46,38,36,64,49,36,48,39,35,130,69,48,194,83,14,
199,91,18,83,25,4,53,37,35,22,18,17,198,92,18,49,36,33,23,19,18,50,47,48,94,60,35,50,51,56,
156,78,46,37,22,17,125,45,5,119,42,4,37,22,19,55,48,51,55,47,50,196,105,51,187,102,55,190,105,55,
170,89,53,34,26,25,57,30,22,76,32,14,198,88,13,48,28,22,175,71,8,74,28,7,196,101,43,186,87,31,
230,143,60,228,140,57,90,45,27,34,23,23,42,28,25,34,24,23,189,84,9,135,52,9,147,61,7,219,123,35,
31,20,18,137,55,5,157,94,41,241,176,68,238,165,60,188,86,10,239,165,56,177,74,6,235,159,56,185,83,8,
241,180,71,235,163,61,186,76,9,191,82,5,227,140,49,229,141,48,229,137,35,236,159,59,225,132,42,51,25,19,
84,36,15,190,82,5,156,60,6,68,54,53,160,61,7,129,64,42,124,63,41,65,51,51,64,56,55,111,60,44,
64,56,55,240,153,64,239,166,73,151,63,12,81,29,4,73,27,5,88,43,26,43,24,16,155,64,12,81,44,34,
56,28,18,57,38,35,54,34,28,118,41,4,122,40,3,68,32,16,64,32,18,117,48,14,127,46,5,146,52,6,
47,33,29,119,45,10,153,61,10,169,65,6,46,20,9,173,81,42,170,64,6,164,79,41,211,100,8,103,50,29,
182,81,27,145,63,14,197,87,7,176,78,26,109,60,37,188,92,42,221,126,38,182,90,43,170,67,6,105,55,25,
109,60,37,177,72,7,189,90,14,89,55,48,37,37,38,29,28,29,39,42,46,37,38,39,53,38,29,22,23,25,
37,37,39,31,32,35,42,44,46,51,50,52,64,48,39,32,33,37,52,50,50,47,43,43,41,39,42,36,37,41,
40,38,41,35,36,39,68,40,30,69,47,42,61,51,50,35,36,40,22,23,25,35,36,39,45,47,49,97,41,16,
31,31,31,30,31,31,32,32,32,30,30,32,107,42,7,213,109,21,214,109,24,215,120,22,235,155,51,232,149,42,
96,39,9,33,20,18,209,110,22,206,110,25,201,137,52,236,157,53,68,21,2,168,72,9,84,25,3,74,37,19,
234,154,46,234,153,45,210,113,18,142,57,5,134,44,5,211,114,19,110,42,6,87,36,12,106,33,4,87,36,12,
102,29,4,145,47,4,151,47,4,193,83,9,152,50,5,173,75,10,89,28,4,145,47,4,179,78,13,87,41,25,
86,42,28,176,66,7,92,53,34,106,53,24,68,38,28,82,50,42,88,33,4,54,48,48,77,41,29,55,49,49,
94,51,40,221,127,23,104,48,12,228,145,34,93,44,12,61,39,32,59,41,37,137,68,48,120,58,36,112,55,36,
130,39,4,113,34,4,173,84,45,141,47,4,149,48,6,82,40,15,181,75,6,110,34,6,94,29,4,185,74,6,
54,22,5,71,25,3,166,62,6,132,44,4,123,44,5,141,52,6,178,68,7,181,66,6,27,27,27,32,27,26,
61,33,25,26,26,26,33,23,22,79,24,6,29,18,16,41,26,21,61,24,5,91,26,3,63,23,2,110,33,5,
28,17,15,58,22,6,116,35,5,87,30,4,39,38,42,40,41,43,38,39,41,31,29,32,37,36,39,32,30,33,
26,15,15,31,27,28,26,16,15,38,26,26,35,27,25,37,25,25,39,33,32,52,50,53,24,15,14,22,17,14,
26,21,20,99,34,6,75,26,4,36,26,25,31,27,24,31,26,23,36,16,8,39,16,8,82,27,4,46,24,17,
150,56,6,169,68,8,227,141,31,34,26,23,160,61,6,25,23,25,38,38,40,44,39,39,55,25,15,37,36,38,
42,36,36,25,24,25,194,84,8,194,87,11,72,56,56,81,59,57,194,95,16,57,46,45,30,30,32,45,40,40,
47,35,34,29,26,29,43,36,37,44,45,49,56,52,53,64,63,66,77,52,39,61,59,62,44,45,49,46,47,51,
66,62,65,54,52,54,74,63,63,122,60,38,48,43,43,63,45,43,107,44,12,202,91,8,234,148,37,111,48,18,
130,50,6,153,60,6,92,34,5,115,46,11,58,25,14,43,34,32,35,25,24,121,72,26,42,28,24,105,41,11,
100,46,19,96,36,6,80,32,16,52,53,59,47,39,39,55,56,61,31,25,25,52,53,59,45,46,50,44,44,48,
52,53,55,231,148,45,181,83,27,145,59,7,241,172,64,161,74,41,59,26,14,236,166,59,148,67,42,140,53,9,
54,56,60,55,56,61,55,56,61,188,89,32,189,87,26,220,119,31,226,137,36,214,111,16,224,133,34,205,101,35,
198,94,28,58,49,50,58,50,50,50,25,19,80,33,14,46,20,9,34,17,10,49,25,19,35,18,12,34,16,10,
33,16,9,52,55,60,125,65,46,84,30,10,55,56,61,129,66,45,225,136,40,139,54,6,232,157,55,62,27,11,
61,25,9,148,56,6,67,30,11,159,60,6,104,40,7,211,104,16,143,54,6,215,120,33,221,131,41,167,81,41,
105,59,46,211,105,13,202,90,8,200,91,10,190,83,7,232,156,63,
};
#define JAMUR_TINGGI 80.0f  // meter
static const int JAMUR_N = sizeof(JAMUR_T) / sizeof(JAMUR_T[0]) / 3;
static void gambarJamur(const float* c, float tanah, int t) {
    if (t < 0 || t > 7000) return;
    float besar = 0.15f + 0.85f * ease(t / 2500.0f), s = JAMUR_TINGGI * besar / 1000.0f;
    float panas = 1.0f - ease((t - 300) / 2500.0f);  // awalnya nyala terang, terus jadi warna asli
    float pudar = 1.0f - ease((t - 5000) / 2000.0f);
    float cam[3];
    const uint64_t urut[] = { A(2) };
    if (!vektor("GET_FINAL_RENDERED_CAM_COORD", urut, 0, cam)) return;
    static float v[sizeof(JAMUR_V) / sizeof(JAMUR_V[0]) / 3][3];
    static int antri[sizeof(JAMUR_T) / sizeof(JAMUR_T[0]) / 3];
    static float jauh[sizeof(JAMUR_T) / sizeof(JAMUR_T[0]) / 3];
    for (int i = 0; i < (int)(sizeof(v) / sizeof(v[0])); i++) {
        v[i][0] = c[0] + JAMUR_V[i * 3] * s;
        v[i][1] = c[1] + JAMUR_V[i * 3 + 1] * s;
        v[i][2] = tanah + JAMUR_V[i * 3 + 2] * s;
    }
    int n = 0;
    for (int i = 0; i < JAMUR_N; i++) {  // cuma sisi yang ngadep kamera
        const float *a = v[JAMUR_T[i * 3]], *b = v[JAMUR_T[i * 3 + 1]], *d = v[JAMUR_T[i * 3 + 2]];
        float x[3], y[3], k[3];
        for (int j = 0; j < 3; j++) { x[j] = b[j] - a[j]; y[j] = d[j] - a[j]; k[j] = cam[j] - a[j]; }
        if ((x[1] * y[2] - x[2] * y[1]) * k[0] + (x[2] * y[0] - x[0] * y[2]) * k[1] + (x[0] * y[1] - x[1] * y[0]) * k[2] <= 0) continue;
        jauh[i] = k[0] * k[0] + k[1] * k[1] + k[2] * k[2];
        antri[n++] = i;
    }
    qsort(antri, n, sizeof(int), [](const void* x, const void* y) {  // yang jauh digambar duluan
        float a = jauh[*(const int*)x], b = jauh[*(const int*)y];
        return a < b ? 1 : (a > b ? -1 : 0);
    });
    for (int u = 0; u < n; u++) {
        int i = antri[u];
        const float *a = v[JAMUR_T[i * 3]], *b = v[JAMUR_T[i * 3 + 1]], *d = v[JAMUR_T[i * 3 + 2]];
        int r = JAMUR_W[i * 3], g = JAMUR_W[i * 3 + 1], bl = JAMUR_W[i * 3 + 2];
        r += (int)((255 - r) * panas); g += (int)((170 - g) * panas); bl += (int)((40 - bl) * panas);
        native("DRAW_POLY", F(a[0]), F(a[1]), F(a[2]), F(b[0]), F(b[1]), F(b[2]), F(d[0]), F(d[1]), F(d[2]),
               A(r), A(g), A(bl), A((int)(255 * pudar)));
    }
}
static void auraRantai(int me, int now) {
    float p[3], tangan[3];
    if (!posisi(me, p)) return;
    if (g_modeRantai && !m1Jalan(now) && !g_ulur && !g_pegang && !g_dimensi && !g_prop && now >= g_rantaiSampai) {
        if (tulang(me, 57005, tangan)) {
            taliLemes(tangan, p[2] - 0.93f, now);
            static int jedaBara = 0;
            if (now >= jedaBara) { jedaBara = now + 300; ptfx("exp_grd_molotov", g_tali[NTALI - 1], 0.08f); }
        }
    }
    if (!g_dimensi) return;
    // ===== DIMENSI RANTAI: domain + lilitan, bola rantai menguncup 3.5-6s, 6s DUAR nuklir, jamur api, penutup =====
    static int udahLedak = 0;
    static float pusat[3], diri[3];
    static int mulaiDim = 0, teriak = 0, asap = 0;
    int t = now - g_dimensi;
    if (mulaiDim != g_dimensi) { mulaiDim = g_dimensi; teriak = asap = 0;
        const uint64_t in[] = { A(me) };
        uint64_t out[8] = {0};
        if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&g_hadap, &out[0], 4);
        memcpy(diri, p, sizeof(diri));
        float h = g_hadap * 0.0174533f;  // pusat domain 14m di depan Ghost Rider
        pusat[0] = p[0] - sinf(h) * 14.0f; pusat[1] = p[1] + cosf(h) * 14.0f; pusat[2] = p[2];
    }
    if (t >= 12000) {
        g_dimensi = 0;
        if (!(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) {
            native("CLEAR_PED_TASKS", A(me));
            native("SET_ENTITY_HEADING", A(me), F(g_hadap));  // balikin arah badan dulu, baru kameranya
        }
        tutupKamera(0);
        return;
    }
    bool jalanKaki = !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff);
    if (t < 12000) {  // Ghost Rider diem di tempat, ngadep pusat
        for (int c : {21, 22, 30, 31}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
        if (jalanKaki) native("SET_ENTITY_HEADING", A(me), F(g_hadap + (t >= 9000 ? 180.0f : 0.0f)));  // penutup: balik badan
    }
    static int pose = 0;
    if (t < 3500) pose = 0;
    if (jalanKaki && t >= 3500 && pose == 0) { pose = 1; gerak(me, "mob100@silkteam", "force_ball", 2); }   // pegang rantai
    if (jalanKaki && t >= 5300 && pose == 1) { pose = 2; gerak(me, "anim@mp_fm_event@intro", "beast_transform", 2); }         // tarik!
    if (jalanKaki && t >= 9000 && pose == 2) { pose = 3; native("CLEAR_PED_TASKS", A(me)); }
    float putar = t * 0.0014f, tanah = pusat[2] - 0.9f;
    int ped[16], n = sekitar(me, 30.0f, ped);
    int mobil[16], nm = 0;
    {
        uint64_t daftar[34] = {16};
        int total = native("GET_PED_NEARBY_VEHICLES", A(me), (uint64_t)(uintptr_t)daftar);
        int punyaku = native("GET_VEHICLE_PED_IS_IN", A(me), A(0));
        for (int i = 0; i < total && i < 16; i++) {
            int v = (int)daftar[i + 1];
            float q[3];
            if (!v || v == punyaku || !posisi(v, q)) continue;
            float x = q[0] - pusat[0], y = q[1] - pusat[1];
            if (x * x + y * y < 400.0f) mobil[nm++] = v;
        }
    }
    if (t >= 3500 && t < 6000) {  // dua rantai dari tangan ke gulungan di pusat (digambar duluan biar kebagian)
        float getar = t >= 5300 ? sinf(t * 0.08f) * 0.25f : 0.0f;
        for (int sisi : { 57005, 18905 }) {
            float tangan[3];
            if (!tulang(me, sisi, tangan)) continue;
            float ujung[3] = { pusat[0], pusat[1], pusat[2] + (sisi == 57005 ? 2.5f : 0.5f) + getar };
            g_rantaiKecil = true;
            garis(tangan, ujung);
            g_rantaiKecil = false;
            apiTaruh(tangan);
            for (int i = 1; i <= 4; i++) {
                float u = i / 5.0f;
                float q[3] = { tangan[0] + (ujung[0] - tangan[0]) * u, tangan[1] + (ujung[1] - tangan[1]) * u, tangan[2] + (ujung[2] - tangan[2]) * u };
                apiTaruh(q);
            }
        }
    }
    if (t >= 1000 && t < 6000) {  // rantai melilit gulungan korban, makin kenceng makin panas
        float kencang = ease((t - 1000) / 4500.0f), rad = 6.0f - 3.5f * kencang;
        for (int l = 0; l < 3; l++) lilit(pusat, rad, -0.8f + l * 1.6f, 1.6f, (l % 2 ? -putar : putar) * 3.0f);
        for (int i = 0; i < 8; i++) {
            float s1 = putar * 5.0f + i * 0.785f;
            float q[3] = { pusat[0] + cosf(s1) * rad, pusat[1] + sinf(s1) * rad, pusat[2] - 0.8f + i * 0.6f };
            apiTaruh(q);
        }
        static int sembur = 0;
        if (now >= sembur) {
            sembur = now + (t < 4500 ? 400 : 180);
            float q[3] = { pusat[0], pusat[1], pusat[2] + 1.5f };
            ptfx("exp_grd_molotov", q, 1.0f + 3.0f * kencang);
        }
        native("DRAW_LIGHT_WITH_RANGE", F(pusat[0]), F(pusat[1]), F(pusat[2] + 2.0f), A(255), A(120), A(20), F(35.0f), F(3.0f + 25.0f * kencang));
    }
    // Bola rantai menguncup: semua rantai mengumpul jadi sfera padat sebelum letupan nuklir.
    if (t >= 3500 && t < 6000) {
        float rapat = ease((t - 3500) / 2500.0f);
        float radius = 13.0f - 11.2f * rapat;
        float tinggiBola = 2.0f + 8.0f * (1.0f - rapat);
        for (int ring = 0; ring < 8; ring++) {
            float elev = -1.15f + ring * 0.3286f;
            float rr = radius * cosf(elev);
            float z = pusat[2] + tinggiBola * 0.5f + radius * sinf(elev);
            for (int seg = 0; seg < 16; seg++) {
                float a = seg * 0.392699f + putar * (ring % 2 ? -1.0f : 1.0f) * (1.0f + ring * 0.12f);
                float b = a + 0.392699f;
                float x[3] = { pusat[0] + cosf(a) * rr, pusat[1] + sinf(a) * rr, z };
                float y[3] = { pusat[0] + cosf(b) * rr, pusat[1] + sinf(b) * rr, z };
                garis(x, y);
            }
        }
        for (int strand = 0; strand < 10; strand++) {
            float a = strand * 0.628319f - putar * 1.7f;
            float x[3] = { pusat[0] + cosf(a) * radius, pusat[1] + sinf(a) * radius, pusat[2] + tinggiBola };
            float y[3] = { pusat[0] - cosf(a) * radius, pusat[1] - sinf(a) * radius, pusat[2] - tinggiBola * 0.25f };
            garis(x, y);
        }
        float inti[3] = { pusat[0], pusat[1], pusat[2] + tinggiBola * 0.45f };
        if (now >= asap) {
            asap = now + 180;
            ptfx("exp_grd_molotov", inti, 1.0f + rapat * 5.0f);
            native("DRAW_LIGHT_WITH_RANGE", F(inti[0]), F(inti[1]), F(inti[2]), A(255), A(90 + (int)(rapat * 55.0f)), A(10), F(12.0f + rapat * 25.0f), F(4.0f + rapat * 20.0f));
        }
    }
    if (t < 6000) {
        float buka = ease(t / 1200.0f);
        // dua cincin raksasa 20m + pilar rantai
        for (int r = 0; r < 2; r++) {
            float rad = (r ? 34.0f : 18.0f) * buka, s0 = r ? -putar : putar;
            for (int i = 0; i < 6; i++) {
                float s1 = s0 + i * 1.0472f, s2 = s1 + 1.0472f;
                float x[3] = { pusat[0] + cosf(s1) * rad, pusat[1] + sinf(s1) * rad, tanah };
                float y[3] = { pusat[0] + cosf(s2) * rad, pusat[1] + sinf(s2) * rad, tanah };
                garis(x, y);
                if (r) { float atas[3] = { x[0], x[1], tanah + 14.0f * buka }; garis(x, atas); apiTaruh(atas); }
            }
        }
        // Segel rantai di tanah: 12 garis radial + cincin luar, seperti pola rantai pada referensi.
        if (t > 500) {
            float segel = ease((t - 500) / 1800.0f);
            for (int i = 0; i < 12; i++) {
                float a = putar * (i % 2 ? -0.45f : 0.45f) + i * 0.523599f;
                float dalam[3] = { pusat[0] + cosf(a) * 3.0f, pusat[1] + sinf(a) * 3.0f, tanah + 0.08f };
                float luar[3] = { pusat[0] + cosf(a) * 34.0f * segel, pusat[1] + sinf(a) * 34.0f * segel, tanah + 0.08f };
                garis(dalam, luar);
            }
        }
        if (t > 1200) {  // sedot semua ke tengah
            for (int i = 0; i < n; i++) {
                float k[3];
                if (!posisi(ped[i], k)) continue;
                native("SET_PED_TO_RAGDOLL", A(ped[i]), A(2000), A(2000), A(0), A(0), A(0), A(0));
                native("SET_ENTITY_VELOCITY", A(ped[i]), F((pusat[0] - k[0]) * 2.0f), F((pusat[1] - k[1]) * 2.0f), F((pusat[2] + 5.0f - k[2]) * 2.5f));
                if (i < 5) garis(pusat, k);
            }
            for (int i = 0; i < nm; i++) {
                float k[3];
                if (!posisi(mobil[i], k)) continue;
                native("SET_ENTITY_VELOCITY", A(mobil[i]), F((pusat[0] - k[0]) * 1.8f), F((pusat[1] - k[1]) * 1.8f), F((pusat[2] + 4.0f - k[2]) * 2.0f));
                if (i < 3) garis(pusat, k);
            }
        }
        native("DRAW_LIGHT_WITH_RANGE", F(pusat[0]), F(pusat[1]), F(pusat[2] + 6.0f), A(255), A(30), A(0), F(45.0f), F(4.0f + 12.0f * t / 4000.0f));
    }
    if (t > 800 && now >= teriak) {  // jeritan neraka dari para korban
        teriak = now + 350;
        for (int i = 0; i < n; i++) native("PLAY_PAIN", A(ped[i]), A(i % 2 ? 6 : 7), A(0), A(0));
        camKick(t < 6000 ? 0.15f : 0.4f, "SMALL_EXPLOSION_SHAKE");
    }
    if (t >= 6000 && udahLedak != g_dimensi) {  // NUKLIR
        udahLedak = g_dimensi;
        ledak(pusat, 5); ptfx("exp_grd_petrol_pump", pusat, 12.0f);
        for (int r = 1; r <= 3; r++)
            for (int i = 0; i < 12; i++) {
                float a = i * 0.523599f + r * 0.18f;
                float q[3] = { pusat[0] + cosf(a) * r * 8.0f, pusat[1] + sinf(a) * r * 8.0f, tanah + 0.5f };
                ledak(q, r == 1 ? 4 : 5); ptfx("exp_grd_petrol_pump", q, 3.0f + r * 0.55f); api(q);
            }
        for (int i = 0; i < n; i++) { float k[3]; if (posisi(ped[i], k)) { hajar(ped[i], 500); native("START_ENTITY_FIRE", A(ped[i])); dorong(ped[i], pusat, k, 60.0f); } }
        for (int i = 0; i < nm; i++) { float k[3]; if (posisi(mobil[i], k)) { ledak(k, 4); dorong(mobil[i], pusat, k, 40.0f); } }
        camKick(1.8f, "LARGE_EXPLOSION_SHAKE");
        native("SET_TIME_SCALE", F(0.25f));
        g_lambat = now + 500;
    }
    static int darah = 0;
    if (t >= 2000 && t < 6000 && now >= darah) {  // korban diremes rantai: berdarah + kebakar
        darah = now + 500;
        for (int i = 0; i < n; i++) {
            native("APPLY_PED_BLOOD", A(ped[i]), A(3), F(0.0f), F(0.0f), F(0.0f), S("wound_sheet"));
            native("START_ENTITY_FIRE", A(ped[i]));
        }
    }
    if (t >= 2000 && t < 6000)  // tiap korban dililit rantai sendiri
        for (int i = 0; i < n && i < 4; i++) {
            float k[3];
            if (posisi(ped[i], k)) lilit(k, 0.45f, -0.3f, 0.8f, putar * 6.0f);
        }
    if (t >= 5300 && t < 6000) {  // dibanting ke tanah pas rantai ditarik
        for (int i = 0; i < n; i++) native("SET_ENTITY_VELOCITY", A(ped[i]), F(0.0f), F(0.0f), F(-35.0f));
        for (int i = 0; i < nm; i++) native("SET_ENTITY_VELOCITY", A(mobil[i]), F(0.0f), F(0.0f), F(-30.0f));
    }
    static int gelombang = 0;
    if (t < 6000) gelombang = 0;
    if (gelombang < 3 && t >= 6600 + gelombang * 600) {  // ledakan susulan, makin lebar
        float rad = 14.0f + gelombang * 7.0f;
        for (int i = 0; i < 8; i++) {
            float q[3] = { pusat[0] + cosf(i * 0.523599f + gelombang * 0.4f) * rad, pusat[1] + sinf(i * 0.523599f + gelombang * 0.4f) * rad, tanah + 0.5f };
            ledak(q, 5); ptfx("exp_grd_petrol_pump", q, 2.5f); api(q);
        }
        camKick(1.2f, "LARGE_EXPLOSION_SHAKE");
        gelombang++;
    }
    if (t >= 6000 && t < 9800) {  // rantai api nuklir melilit batang jamur, naik ke atas
        float u = ease((t - 6000) / 2000.0f);
        for (int l = 0; l < 4; l++) {
            float rad = 3.5f + l * 1.3f, z = l * 6.0f * u;
            lilit(pusat, rad, z, 5.0f * u, (l % 2 ? -putar : putar) * 4.0f);
            for (int i = 0; i < 4; i++) {
                float s1 = (l % 2 ? -putar : putar) * 4.0f + i * 1.571f;
                float q[3] = { pusat[0] + cosf(s1) * rad, pusat[1] + sinf(s1) * rad, pusat[2] + z + 1.25f * i * u };
                apiTaruh(q);
            }
        }
        static int nyala = 0;
        if (now >= nyala) {
            nyala = now + 260;
            float s1 = putar * 6.0f;
            float q[3] = { pusat[0] + cosf(s1) * 5.0f, pusat[1] + sinf(s1) * 5.0f, pusat[2] + 10.0f * u };
            ptfx("exp_grd_petrol_pump", q, 1.5f);
        }
    }
    bomAtom(pusat, tanah, t - 6000, 34.0f, now);
    if (t >= 6000) {  // jamur api: batang naik, kepala melebar, rantai terbakar di dalemnya
        float u = ease((t - 6000) / 2000.0f), tinggi = 5.0f + 34.0f * u, lebar = 5.0f + 17.0f * u;
        for (int i = 0; i < 6; i++) {  // rantai dulu dikit api, sisanya di tepi kepala
            float s1 = putar * 2.0f + i * 1.0472f;
            float bawah[3] = { pusat[0] + cosf(s1) * 2.0f, pusat[1] + sinf(s1) * 2.0f, tanah };
            float atas[3] = { pusat[0] + cosf(s1 + 1.5f) * lebar, pusat[1] + sinf(s1 + 1.5f) * lebar, tanah + tinggi };
            apiTaruh(atas);
            garis(bawah, atas);
        }
        lilit(pusat, lebar, tinggi - 1.9f, 2.5f, putar * 3.0f);  // mahkota rantai api di kepala jamur
        for (int i = 0; i < 16; i++) {
            float q[3] = { pusat[0] + cosf(i * 0.393f - putar * 3.0f) * lebar, pusat[1] + sinf(i * 0.393f - putar * 3.0f) * lebar, tanah + tinggi };
            apiTaruh(q);
        }
        // Gelombang kejut bertingkat: cincin api melebar dari kaki jamur.
        if (t >= 6100 && t < 11200) {
            float umur = (t - 6100) / 5100.0f;
            for (int r = 0; r < 3; r++) {
                float rad = 5.0f + umur * (25.0f + r * 11.0f) + r * 3.0f;
                float z = tanah + 0.25f + r * 0.45f;
                for (int i = 0; i < 12; i++) {
                    float a = i * 0.523599f + putar * (r % 2 ? -1.0f : 1.0f);
                    float b = a + 0.523599f;
                    float x[3] = { pusat[0] + cosf(a) * rad, pusat[1] + sinf(a) * rad, z };
                    float y[3] = { pusat[0] + cosf(b) * rad, pusat[1] + sinf(b) * rad, z };
                    garis(x, y);
                }
            }
        }
        // Kolom asap panas dan percikan di sisi awan jamur.
        if (t >= 6200 && t < 10800 && now >= asap) {
            asap = now + 300;
            for (int i = 0; i < 3; i++) {
                float a = putar * 1.7f + i * 2.0944f;
                float q[3] = { pusat[0] + cosf(a) * lebar * 0.62f, pusat[1] + sinf(a) * lebar * 0.62f, tanah + tinggi * (0.55f + 0.12f * i) };
                ptfx("exp_grd_molotov", q, 4.5f);
            }
        }
        if (now >= asap && t < 11000) {
            asap = now + 220;
            for (int i = 1; i <= 4; i++) { float q[3] = { pusat[0], pusat[1], tanah + tinggi * i / 4.0f }; ptfx("exp_grd_petrol_pump", q, 2.5f); }
            for (int i = 0; i < 6; i++) {
                float q[3] = { pusat[0] + cosf(i * 1.047f - putar) * lebar * 0.7f, pusat[1] + sinf(i * 1.047f - putar) * lebar * 0.7f, tanah + tinggi };
                ptfx("exp_grd_molotov", q, 3.5f);
            }
        }
        native("DRAW_LIGHT_WITH_RANGE", F(pusat[0]), F(pusat[1]), F(tanah + tinggi), A(255), A(140), A(40), F(90.0f), F(t < 6400 ? 60.0f : 15.0f));
    }
    // kamera
    if (t < 2300) kamera(pusat, 150.0f + t * 0.02f, 16.0f - t * 0.001f, 5.0f, 1.5f, 55.0f);          // nyorot lilitan
    else if (t < 3500) kamera(pusat, 60.0f + (t - 2300) * 0.06f, 9.0f, 0.5f, 2.0f, 50.0f);           // muter deket lilitan
    else if (t < 4700) kamera(diri, 20.0f - (t - 3500) * 0.008f, 3.2f, 0.4f, 0.3f, 45.0f);           // cutscene: depan Ghost Rider
    else if (t < 5300) kamera(diri, 65.0f, 2.6f, -0.3f, 0.3f, 40.0f);                                // samping: dua rantai ketegang
    else if (t < 6000) kamera(diri, 10.0f, 2.2f - (t - 5300) * 0.0008f, 0.6f, 0.6f, 35.0f);          // close up pas narik
    else if (t < 9000) {                                                                            // DUAR: mundur ke langit
        float u = ease((t - 6000) / 1500.0f);
        kamera(pusat, 180.0f + (t - 6000) * 0.008f, 24.0f + 31.0f * u, 10.0f + 32.0f * u, 3.0f + 9.0f * u, 65.0f);
    }
    else if (t < 10500) kamera(diri, 180.0f, 2.4f + (t - 9000) * 0.0006f, -0.5f, 0.6f, 50.0f);       // penutup: dari bawah, jamur di belakang
    else kamera(diri, 180.0f - (t - 10500) * 0.015f, 3.3f + (t - 10500) * 0.002f, 0.2f, 0.5f, 55.0f);
}
static void buangApi() {
    if (g_apiKepala) native("STOP_PARTICLE_FX_LOOPED", A(g_apiKepala), A(0));
    g_apiKepala = 0;
}
static void kebal(int me, int v) {
    native("SET_ENTITY_PROOFS", A(me), A(v), A(v), A(v), A(v), A(v), A(v), A(v), A(v));
    native("SET_PED_CAN_RAGDOLL", A(me), A(!v));
}

static void berubah(int me, int now);

// ===== Suara "hola bitches" (AAudio, Android 8+) + teks terjemahan =====
#if __has_include("hola_audio.h")
#  include "hola_audio.h"
#  define ADA_HOLA 1
#else
static const short HOLA[] = { 0 };
#  define ADA_HOLA 0
#endif
static const int HOLA_N = sizeof(HOLA) / sizeof(HOLA[0]);
#if __has_include("dimensi_audio.h")
#  include "dimensi_audio.h"
#else
static const short DIMENSI[] = { 0 };
#endif
static const int DIMENSI_N = sizeof(DIMENSI) / sizeof(DIMENSI[0]);
#if __has_include("kiamat_audio.h")
#  include "kiamat_audio.h"
#else
static const short KIAMAT[] = { 0 };
#endif
static const int KIAMAT_N = sizeof(KIAMAT) / sizeof(KIAMAT[0]);
static const short* g_pcm = HOLA;  // suara yang lagi diputer
static int g_pcmN = 0;
static void* g_suara = nullptr;
static int g_suaraPos = 0, g_holaSampai = 0;

static void* aa(const char* nama) {
    static void* lib = dlopen("libaaudio.so", RTLD_NOW);
    return lib ? dlsym(lib, nama) : nullptr;
}
static int isiSuara(void*, void*, void* keluar, int32_t n) {
    short* o = (short*)keluar;
    for (int i = 0; i < n; i++) o[i] = g_suaraPos < g_pcmN ? g_pcm[g_suaraPos++] : 0;
    return g_suaraPos < g_pcmN ? 0 : 1;  // 0 = lanjut, 1 = stop
}
static void tutupSuara() {
    auto tutup = (int (*)(void*))aa("AAudioStream_close");
    if (g_suara && tutup) tutup(g_suara);
    g_suara = nullptr;
}
static void putarSuara(const short* pcm, int n) {
    tutupSuara();
    g_pcm = pcm;
    g_pcmN = n;
    g_suaraPos = 0;
    auto buat = (int (*)(void**))aa("AAudio_createStreamBuilder");
    auto format = (void (*)(void*, int32_t))aa("AAudioStreamBuilder_setFormat");
    auto rate = (void (*)(void*, int32_t))aa("AAudioStreamBuilder_setSampleRate");
    auto kanal = (void (*)(void*, int32_t))aa("AAudioStreamBuilder_setChannelCount");
    auto panggil = (void (*)(void*, int (*)(void*, void*, void*, int32_t), void*))aa("AAudioStreamBuilder_setDataCallback");
    auto buka = (int (*)(void*, void**))aa("AAudioStreamBuilder_openStream");
    auto hapus = (int (*)(void*))aa("AAudioStreamBuilder_delete");
    auto mulai = (int (*)(void*))aa("AAudioStream_requestStart");
    void* b = nullptr;
    if (!buat || !format || !rate || !kanal || !panggil || !buka || !hapus || !mulai || buat(&b) != 0) return;
    format(b, 1);  // PCM 16-bit
    rate(b, 22050);
    kanal(b, 1);
    panggil(b, isiSuara, nullptr);
    if (buka(b, &g_suara) == 0) mulai(g_suara); else g_suara = nullptr;
    hapus(b);
}
static void bunyiHola(int now) {
    g_holaSampai = now + HOLA_N * 1000 / 22050;
    putarSuara(HOLA, HOLA_N);
}
static void teksHola(int now) {
    if (now >= g_holaSampai) return;
    native("SET_TEXT_CENTRE", A(1));
    native("SET_TEXT_OUTLINE");
    tulis("Halo, para pendosa", 0.5f, 0.8f, 0.6f);
}

// ===== Urutan berubah: jongkok pegang kepala -> badan ke belakang + darah -> api =====
static const char* SAKIT = "amb@code_human_cower@male@base";
static const char* NGAMUK = "anim@mp_fm_event@intro";
static int g_mulai = 0, g_fase = 0, g_bara = 0, g_percik = 0;

static void diTulang(int me, int tulang, const char* efek, float skala) {
    float b[3];
    const uint64_t in[] = { A(me), A(tulang), F(0.0f), F(0.0f), F(0.0f) };
    if (vektor("GET_PED_BONE_COORDS", in, 5, b)) ptfx(efek, b, skala);
}
static void main_anim(int me, const char* dict, const char* klip) {
    native("TASK_PLAY_ANIM", A(me), S(dict), S(klip), F(4.0f), F(-4.0f), A(-1), A(1), F(0.0f), A(0), A(0), A(0));
}

static void tegak(int me) {
    native("FREEZE_ENTITY_POSITION", A(me), A(0));
    native("SET_ENTITY_ROTATION", A(me), F(0.0f), F(0.0f), F(g_hadap), A(2), A(1));
}

// ===== Adegan berubah (sinematik) =====
static void skin(int now);
static int g_cam = 0;
static float g_alas[3];
static bool g_camNyala = false;
static int g_lepasSampai = 0;
static int g_camWaktu = 0;  // terakhir kali kamera sinematik dipake
#define KAMERA_SINEMATIK 1  // ganti 0 kalo kamera masih nyangkut
static bool g_camPemain = false;  // lagi muterin kamera pemain (cuma pas berubah)
static int g_camTerakhir = 0;
static bool g_perluCek = false;
static void tutupKamera(int halus) {
    // Hard restore: paksa GTA keluar dari SEMUA scripted camera dan kembali
    // ke kamera gameplay/player. Fungsi ini sengaja tetap mengirim native walau
    // flag internal g_camNyala sudah false (flag bisa tertinggal dari jurus lain).
    if (!g_camNyala) return;
    int transisi = halus > 0 ? halus : 250;

    if (g_cam) {
        native("SET_CAM_ACTIVE", A(g_cam), A(0));
    }

    native("RENDER_SCRIPT_CAMS", A(0), A(1), A(transisi), A(1), A(0), A(0));
    native("ACTIVATE_GAMEPLAY_CAM");
    native("CLEAR_FOCUS");

    int player = native("PLAYER_PED_ID");
    if (player) native("SET_FOCUS_ENTITY", A(player));

    g_camPemain = false;
    g_camNyala = false;
    g_camWaktu = 0;
    g_lepasSampai = native("GET_GAME_TIMER") + 1800;
}
static void nyalakanKamera() {
    g_camWaktu = native("GET_GAME_TIMER");
    if (g_camNyala) return;
    if (!g_cam || !(native("DOES_CAM_EXIST", A(g_cam)) & 0xff)) g_cam = native("CREATE_CAM", S("DEFAULT_SCRIPTED_CAMERA"), A(1));
    native("SET_CAM_ACTIVE", A(g_cam), A(1));
    native("RENDER_SCRIPT_CAMS", A(1), A(1), A(500), A(1), A(0), A(0));
    g_camNyala = true;
}
// kamera bebas: posisi + titik yang disorot
static void kameraLihat(const float* dari, const float* ke, float fov) {
    if (!KAMERA_SINEMATIK) return;
    nyalakanKamera();
    g_perluCek = true;
    g_camTerakhir = native("GET_GAME_TIMER");
    native("SET_CAM_COORD", A(g_cam), F(dari[0]), F(dari[1]), F(dari[2]));
    native("POINT_CAM_AT_COORD", A(g_cam), F(ke[0]), F(ke[1]), F(ke[2]));
    native("SET_CAM_FOV", A(g_cam), F(fov));
}
// kamera muterin titik p: sudut 0 = dari depan
static void kamera(const float* p, float sudut, float jarak, float tinggi, float lihat, float fov) {
    float r = (g_hadap + sudut) * 0.0174533f;
    float dari[3] = { p[0] - sinf(r) * jarak, p[1] + cosf(r) * jarak, p[2] + tinggi };
    float ke[3] = { p[0], p[1], p[2] + lihat };
    kameraLihat(dari, ke, fov);
}
static void kameraPemain(const float* p, float sudut, float jarak, float tinggi, float lihat, float fov) {
    kamera(p, sudut, jarak, tinggi, lihat, fov);  // sinematik lagi
}
// pengaman: kalo abis adegan kamera masih nyangkut, jalan dikit langsung dilepas paksa
static void jagaKamera(int me, int now) {
    if (!g_perluCek || now - g_camTerakhir < 600) return;
    const uint64_t in[] = { A(me) };
    uint64_t out[8] = {0};
    float laju = 0;
    if (g_call("GET_ENTITY_SPEED", in, 1, out)) memcpy(&laju, &out[0], 4);
    bool stik = (native("IS_DISABLED_CONTROL_PRESSED", A(0), A(30)) & 0xff) || (native("IS_DISABLED_CONTROL_PRESSED", A(0), A(31)) & 0xff);
    if (laju < 0.8f && !stik) return;
    native("RENDER_SCRIPT_CAMS", A(0), A(0), A(0), A(1), A(0), A(0));
    native("DESTROY_ALL_CAMS", A(0));
    native("ACTIVATE_GAMEPLAY_CAM");
    native("CLEAR_FOCUS");
    g_cam = 0;
    g_camNyala = false;
    g_perluCek = false;
}

static void bara(int me, int tul) {
    float b[3];
    if (tulang(me, tul, b)) apiTaruh(b);
}

// true = lagi proses berubah
static bool proses(int me, int now) {
    if (!g_mulai) return false;
    int t = now - g_mulai;
    for (int c : {21, 22, 23, 24, 25, 30, 31, 140, 141, 142}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    if (g_fase == 0) {
        if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) {  // di kendaraan: langsung berubah
            g_mulai = 0;
            berubah(me, now);
            return false;
        }
        const uint64_t in[] = { A(me) };
        uint64_t out[8] = {0};
        if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&g_hadap, &out[0], 4);
    }
    if (g_lambat && now >= g_lambat) waktuNormal();
    if (g_fase >= 4) { skin(now); me = native("PLAYER_PED_ID"); kebal(me, 1); }
    float p[3];
    if (!posisi(me, p)) {
        if (t > 7200) { g_mulai = 0; tutupKamera(0); waktuNormal(); }
        return t <= 7200;
    }
    g_nApi = 0;

    if (g_fase == 0) {  // 1. jantung berdetak, jatoh kesakitan
        g_fase = 1;
        main_anim(me, SAKIT, "base");
    } else if (g_fase == 1 && t > 1600) {  // 2. tangan mulai kebakar
        g_fase = 2;
        native("APPLY_PED_BLOOD", A(me), A(3), F(0.0f), F(0.0f), F(0.0f), S("wound_sheet"));
    } else if (g_fase == 2 && t > 3000) {  // 3. badan ketarik ke belakang
        g_fase = 3;
        memcpy(g_alas, p, sizeof(g_alas));
        main_anim(me, NGAMUK, "beast_transform");
    } else if (g_fase == 3 && t > 4600) {  // 4. kepala meledak jadi api, ganti wujud
        g_fase = 4;
        ptfx("exp_grd_petrol_pump", p, 0.6f);
        native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.5f));
        native("SET_TIME_SCALE", F(0.4f));
        g_lambat = now + 300;
        native("SET_ENTITY_COORDS_NO_OFFSET", A(me), F(g_alas[0]), F(g_alas[1]), F(g_alas[2]), A(0), A(0), A(0));  // dibanting turun
        tegak(me);
        berubah(me, now);
    } else if (g_fase == 4 && t > 4900 && !g_tuju) {  // 5. raungan di wujud baru
        g_fase = 5;
        main_anim(me, NGAMUK, "beast_transform");
    } else if (g_fase == 5 && t > 5800) {  // 6. ancang-ancang hantam tanah
        g_fase = 6;
        main_anim(me, "mob100@silkteam", "shockwaves");
    } else if (g_fase == 6 && t > 6250) {  // 7. DUAR: cincin api + slow motion
        g_fase = 7;
        for (int i = 0; i < 8; i++) {
            float q[3] = { p[0] + cosf(i * 0.785f) * 3.0f, p[1] + sinf(i * 0.785f) * 3.0f, p[2] - 0.9f };
            ptfx("exp_grd_molotov", q, 1.2f);
        }
        native("SHAKE_GAMEPLAY_CAM", S("LARGE_EXPLOSION_SHAKE"), F(0.35f));
        native("SET_TIME_SCALE", F(0.35f));
        g_lambat = now + 250;
    }

    // badan ketarik ke udara, dada ngebusung, kejang makin keras
    if (g_fase == 3) {
        float k = (t - 3000) / 1400.0f;
        if (k > 1.0f) k = 1.0f;
        float halus = k * k * (3.0f - 2.0f * k), kejang = sinf(t * 0.09f) * 3.0f * k;
        native("FREEZE_ENTITY_POSITION", A(me), A(1));
        native("SET_ENTITY_COORDS_NO_OFFSET", A(me), F(g_alas[0]), F(g_alas[1]), F(g_alas[2] + halus * 0.9f), A(0), A(0), A(0));
        native("SET_ENTITY_ROTATION", A(me), F(halus * 28.0f + kejang), F(kejang * 0.6f), F(g_hadap), A(2), A(1));
        for (int i = 0; i < 12; i++) {  // pusaran api ngangkat badan
            float s0 = i * 0.524f + t * 0.012f, r = 1.3f - halus * 0.6f;
            float q[3] = { g_alas[0] + cosf(s0) * r, g_alas[1] + sinf(s0) * r, g_alas[2] - 0.9f + i * 0.17f * halus };
            apiTaruh(q);
        }
    }
    // api nyebar: tangan -> lengan -> dada -> kepala
    if (t > 1600) { bara(me, 57005); bara(me, 18905); }
    if (t > 2500) { bara(me, 28252); bara(me, 61163); }  // lengan bawah
    if (t > 3300) bara(me, 24818);
    if (t > 3900) bara(me, 31086);
    if (g_fase >= 4) {  // gelombang api di tanah
        float r = (t - 4600) * 0.004f;
        for (int i = 0; i < 16; i++) {
            float q[3] = { p[0] + cosf(i * 0.3927f) * r, p[1] + sinf(i * 0.3927f) * r, p[2] - 0.95f };
            apiTaruh(q);
        }
    }
    sisaApi();

    // cahaya denyut kayak detak jantung, makin cepet
    float denyut = fabsf(sinf(t * t * 0.0000012f + t * 0.004f));
    native("DRAW_LIGHT_WITH_RANGE", F(p[0]), F(p[1]), F(p[2] + 0.8f), A(255), A(100), A(0), F(4.0f + t * 0.002f), F(2.0f + denyut * 10.0f));

    // kamera
    if (t < 1600) kameraPemain(p, 25.0f, 2.6f - t * 0.0006f, 0.2f, 0.2f, 45.0f);               // mendekat dari depan
    else if (t < 3000) kameraPemain(p, 75.0f, 1.6f, -0.1f, 0.0f, 35.0f);                         // close up tangan
    else if (t < 4600) kameraPemain(p, 75.0f - (t - 3000) * 0.09f, 2.8f, 0.3f, 0.4f, 45.0f);    // muter ke depan
    else if (t < 5800) kameraPemain(p, -10.0f, 2.2f + (t - 4600) * 0.0012f, -0.6f, 0.5f, 55.0f);
    else kameraPemain(p, -35.0f + (t - 5800) * 0.03f, 3.6f, -0.7f, 0.1f, 60.0f);               // rendah, nyorot hantaman               // dari bawah, mundur

    if (t > 7200) {
        g_mulai = 0;
        tegak(me);
        native("CLEAR_PED_TASKS", A(me));
        tutupKamera(900);
        waktuNormal();
        g_efek = now - 450;  // gelombang penutup
        g_bara = now + 2500;
    }
    return true;
}

// ganti model: dicoba tiap frame sampe ke-load (maks 5 detik)
static void skin(int now) {
    if (!g_tuju) return;
    if (now > g_gantiSampai) { g_tuju = 0; return; }
    native("REQUEST_MODEL", A(g_tuju));
    if (!(native("HAS_MODEL_LOADED", A(g_tuju)) & 0xff)) return;
    native("SET_PLAYER_MODEL", A(native("PLAYER_ID")), A(g_tuju));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(g_tuju));
    int me = native("PLAYER_PED_ID");
    native("SET_PED_DEFAULT_COMPONENT_VARIATION", A(me));
    g_tuju = 0;
}

static void beres(int me) {  // balikin semua yang diubah
    native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(native("PLAYER_ID")), F(1.0f));
    native("SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE", A(me), A(0));
    native("CLEAR_PED_SECONDARY_TASK", A(me));
}
static void berubah(int me, int now) {
    g_on = !g_on;
    if (!g_on) {
        beres(me); tutupTatap(); tutupSuara();
        if (g_dimensi || g_kiamat) native("CLEAR_PED_TASKS", A(me));
        float q[3];
        if (posisi(me, q)) native("REMOVE_PARTICLE_FX_IN_RANGE", F(q[0]), F(q[1]), F(q[2]), F(150.0f));
    }
    g_susul = 0;
    if (g_sinemaSampai) { g_sinemaSampai = 0; tutupKamera(0); }
    buangApi();
    kebal(me, g_on);
    g_aura = g_on;
    g_jejak = g_tembok = g_air = g_amuk = false;
    g_modeRantai = false;
    g_korban = g_pegang = g_dimensi = 0;
    g_kiamat = g_badai = g_ubah = 0;
    hapusMeteor();
    g_ulur = 0; g_tekan = g_ulurPegang = false;
    int sekarang = native("GET_ENTITY_MODEL", A(me));
    int gr = native("GET_HASH_KEY", S("ghostbleber"));  // skin dari dlc_ghostbleber.rpf
    if (g_on && sekarang != gr && (native("IS_MODEL_IN_CDIMAGE", A(gr)) & 0xff)) { g_asli = sekarang; g_tuju = gr; }
    else if (!g_on && g_asli && sekarang == gr) g_tuju = g_asli;
    g_gantiSampai = now + 5000;
    float p[3];
    if (posisi(me, p)) ptfx("exp_grd_molotov", p, 1.5f);
    native("PLAY_SOUND_FRONTEND", A(-1), S("FocusIn"), S("HintCamSounds"), A(1));
}

static int g_tatap = 0, g_tatapMulai = 0;
static bool tulang(int ped, int id, float* p);
static int g_tinju = 0;
static void jurus(int me, int now) {
    float aku[3], cam[3], rot[3], t[3];
    const uint64_t urut[] = { A(2) };
    if (!posisi(me, aku) || !vektor("GET_GAMEPLAY_CAM_COORD", urut, 0, cam) || !vektor("GET_GAMEPLAY_CAM_ROT", urut, 1, rot)) return;
    float p = rot[0] * 0.0174533f, y = rot[2] * 0.0174533f;
    float maju[3] = { -sinf(y) * cosf(p), cosf(y) * cosf(p), sinf(p) };
    for (int i = 0; i < 3; i++) t[i] = cam[i] + maju[i] * 60.0f;
    float jauh[3] = { t[0], t[1], t[2] };
    g_kenaEnt = 0;
    if (!kena(me, cam, jauh, t)) memcpy(t, jauh, sizeof(t));
    bool orang = g_kenaEnt && (native("IS_ENTITY_A_PED", A(g_kenaEnt)) & 0xff);
    bool mobil = g_kenaEnt && (native("IS_ENTITY_A_VEHICLE", A(g_kenaEnt)) & 0xff);
    int ped[16], n;
    g_jeda = now + 500;
    if (g_pilih == 8 || (g_pilih >= 24 && g_pilih <= 32)) {  // badai rantai susulan
        g_badai = now; g_badaiJurus = g_pilih;
        memcpy(g_pusatBadai, (g_pilih == 28 || g_pilih == 29 || g_pilih == 32) ? t : aku, sizeof(g_pusatBadai));
    }
    switch (g_pilih) {
    case 0: g_aura = !g_aura; if (!g_aura) buangApi(); camKick(0.15f, "SMALL_EXPLOSION_SHAKE"); break;
    case 1: g_motorSampai = now + 5000; camKick(0.2f, "SMALL_EXPLOSION_SHAKE"); break;
    case 2: g_jejak = !g_jejak; break;
    case 3: g_tembok = !g_tembok; break;
    case 4: g_air = !g_air; break;
    case 5: rantai(aku, t); if (orang) hajar(g_kenaEnt, 60); camKick(0.25f, "SMALL_EXPLOSION_SHAKE"); break;
    case 6: if (orang) { rantai(aku, t); hajar(g_kenaEnt, 5); dorong(g_kenaEnt, t, aku, 22.0f); } camKick(0.2f, "SMALL_EXPLOSION_SHAKE"); break;
    case 7: if (mobil) { rantai(aku, t); ikat(g_kenaEnt); dorong(g_kenaEnt, t, aku, 20.0f); } camKick(0.2f, "SMALL_EXPLOSION_SHAKE"); break;
    case 8:
        n = sekitar(me, 10.0f, ped);
        for (int i = 0; i < n; i++) { float b[3]; if (posisi(ped[i], b)) { rantai(aku, b); hajar(ped[i], 40); dorong(ped[i], aku, b, 18.0f); } }
        camKick(0.3f, "SMALL_EXPLOSION_SHAKE"); break;
    case 9: rantai(aku, t); dorong(me, aku, t, 40.0f); camKick(0.2f, "SMALL_EXPLOSION_SHAKE"); break;
    case 10: rantai(aku, t); ledak(t, 4); camKick(0.4f, "SMALL_EXPLOSION_SHAKE"); break;
    case 11:  // tatapan: ada adegannya sendiri (jalanTatap)
        if (!orang) { n = sekitar(me, 6.0f, ped); g_kenaEnt = n ? ped[0] : 0; }
        if (g_kenaEnt && !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) && !(native("IS_PED_IN_ANY_VEHICLE", A(g_kenaEnt), A(0)) & 0xff)) {
            g_tatap = g_kenaEnt; g_tatapMulai = now; g_jeda = now + 4500;
        }
        break;
    case 12:  // napas api: semburan dari mulut (efekSusul)
        g_susul = 12; g_susulMulai = now; g_jeda = now + 1000; camKick(0.2f, "SMALL_EXPLOSION_SHAKE"); break;
    case 13:  // bola api: terbang dulu baru meledak
        g_susul = 13; g_susulMulai = now; memcpy(g_susulKe, t, sizeof(t));
        if (!tulang(me, 57005, g_susulDari)) memcpy(g_susulDari, aku, sizeof(aku));
        camKick(0.25f, "SMALL_EXPLOSION_SHAKE"); break;
    case 14:  // tinju api: combo dari animasi game
        if (!(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) { hadapBidik(me); g_tinju = now; g_jeda = now + 2100; break; }
        n = sekitar(me, 3.0f, ped);
        if (n) { float b[3]; if (posisi(ped[0], b)) { hajar(ped[0], 80); native("START_ENTITY_FIRE", A(ped[0])); dorong(ped[0], aku, b, 25.0f); ptfx("exp_grd_molotov", b, 1.0f); } }
        camKick(0.3f, "SMALL_EXPLOSION_SHAKE"); break;
    case 15:
        for (int i = 0; i < 8; i++) { float b[3] = { aku[0] + cosf(i * 0.785f) * 5.0f, aku[1] + sinf(i * 0.785f) * 5.0f, aku[2] - 0.8f }; ledak(b, 3); }
        g_jeda = now + 1500;
        camKick(0.5f, "SMALL_EXPLOSION_SHAKE"); break;
    case 16:
        g_susul = 16; g_susulMulai = now; memcpy(g_susulKe, t, sizeof(t));  // meteor turun dari langit
        g_jeda = now + 2000;
        camKick(0.35f, "SMALL_EXPLOSION_SHAKE"); break;
    case 17:
        if (mobil) {
            native("SET_VEHICLE_COLOURS", A(g_kenaEnt), A(12), A(12));
            native("SET_ENTITY_PROOFS", A(g_kenaEnt), A(0), A(1), A(1), A(0), A(0), A(0), A(0), A(0));
            native("START_ENTITY_FIRE", A(g_kenaEnt));
        }
        camKick(0.25f, "SMALL_EXPLOSION_SHAKE"); break;
    case 18:
        if (!g_amuk) {  // bangkit: gelombang api + semua orang kelempar
            for (int i = 0; i < 12; i++) {
                float q[3] = { aku[0] + cosf(i * 0.524f) * 4.0f, aku[1] + sinf(i * 0.524f) * 4.0f, aku[2] - 0.9f };
                ptfx("exp_grd_petrol_pump", q, 0.8f); api(q);
            }
            n = sekitar(me, 20.0f, ped);
            for (int i = 0; i < n; i++) { float b[3]; if (posisi(ped[i], b)) { hajar(ped[i], 30); dorong(ped[i], aku, b, 30.0f); } }
        }
        g_amuk = !g_amuk; camKick(0.3f, "SMALL_EXPLOSION_SHAKE");
        if (g_amuk) {
            const uint64_t in[] = { A(me) };
            uint64_t out[8] = {0};
            if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&g_hadap, &out[0], 4);
            g_ubah = now; g_jeda = now + 4200;
        }
        break;
    case 19: g_modeRantai = !g_modeRantai; camKick(0.15f, "SMALL_EXPLOSION_SHAKE"); break;
    case 20:  // cekik: orang doang
        if (!orang) { n = sekitar(me, 10.0f, ped); g_kenaEnt = n ? ped[0] : 0; }
        pegang(g_kenaEnt, 1);
        break;
    case 21:  // kendali: orang atau mobil
        if (!orang && !mobil) {
            n = sekitar(me, 10.0f, ped);
            g_kenaEnt = n ? ped[0] : native("GET_CLOSEST_VEHICLE", F(aku[0]), F(aku[1]), F(aku[2]), F(12.0f), A(0), A(70));
        }
        if (!(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) || g_kenaEnt != native("GET_VEHICLE_PED_IS_IN", A(me), A(0)))
            pegang(g_kenaEnt, 2);
        break;
    case 22: g_dimensi = now; g_jeda = now + 12500; g_holaSampai = 0; putarSuara(DIMENSI, DIMENSI_N); break;
    case 24: case 25: case 26: case 27: case 30: case 31: {  // jurus massal ke semua orang sekitar
        n = sekitar(me, 30.0f, ped);
        for (int i = 0; i < n; i++) {
            float b[3];
            if (!posisi(ped[i], b)) continue;
            if (g_pilih == 24) { hajar(ped[i], 20); dorong(ped[i], aku, b, 35.0f); }
            else if (g_pilih == 25) { hajar(ped[i], 60); ledak(b, 3); api(b); }
            else if (g_pilih == 26) { rantai(aku, b); hajar(ped[i], 60); native("START_ENTITY_FIRE", A(ped[i])); }
            else if (g_pilih == 27) { rantai(aku, b); hajar(ped[i], 20); dorong(ped[i], b, aku, 22.0f); native("START_ENTITY_FIRE", A(ped[i])); }
            else {
                hajar(ped[i], g_pilih == 31 ? 100 : 5);
                native("SET_ENTITY_VELOCITY", A(ped[i]), F(0.0f), F(0.0f), F(g_pilih == 30 ? 20.0f : -35.0f));
                ptfx("exp_grd_molotov", b, 0.6f);
            }
        }
        ptfx("exp_grd_petrol_pump", aku, 1.2f);
        camKick(0.5f, "LARGE_EXPLOSION_SHAKE");
        g_jeda = now + 1500;
        break;
    }
    case 28:  // garis kiamat: ledakan beruntun ke depan
        for (int i = 1; i <= 14; i++) {
            float q[3] = { aku[0] - sinf(y) * i * 5.0f, aku[1] + cosf(y) * i * 5.0f, aku[2] - 0.8f };
            ledak(q, 3); api(q);
        }
        camKick(0.6f, "LARGE_EXPLOSION_SHAKE"); g_jeda = now + 2000; break;
    case 29: dorong(me, aku, t, 70.0f); ledak(t, 4); ptfx("exp_grd_molotov", aku, 1.5f); g_jeda = now + 1500; break;
    case 32:  // bombardir titik bidik
        for (int i = 0; i < 10; i++) {
            float q[3] = { t[0] + cosf(i * 2.4f) * (i * 1.2f), t[1] + sinf(i * 2.4f) * (i * 1.2f), t[2] };
            ledak(q, i % 2 ? 4 : 5); ptfx("exp_grd_petrol_pump", q, 0.7f);
        }
        camKick(0.7f, "LARGE_EXPLOSION_SHAKE"); g_jeda = now + 3000; break;
    case 33: {  // AMUKAN KIAMAT: adegannya di efekAmuk
        const uint64_t in[] = { A(me) };
        uint64_t out[8] = {0};
        if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&g_hadap, &out[0], 4);
        memcpy(g_pusatKiamat, aku, sizeof(g_pusatKiamat));
        g_kiamat = now; g_jeda = now + 11000; g_holaSampai = 0; putarSuara(KIAMAT, KIAMAT_N); break;
    }
    case 23:  // meteor neraka: 7 ledakan di titik bidik
        ledak(t, 4);
        for (int i = 0; i < 6; i++) {
            float q[3] = { t[0] + cosf(i * 1.047f) * 5.0f, t[1] + sinf(i * 1.047f) * 5.0f, t[2] };
            ledak(q, 4); api(q); ptfx("exp_grd_petrol_pump", q, 0.6f);
        }
        camKick(0.7f, "LARGE_EXPLOSION_SHAKE");
        g_jeda = now + 4000;
        break;
    }
}

static bool naikMotor(int me) {  // lagi nunggangin Motor Neraka
    return g_motor && (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) && native("GET_VEHICLE_PED_IS_IN", A(me), A(0)) == g_motor;
}
// bodi motor custom (ghost_rider.ydr) ditempel di atas daemon yang dibikin tembus pandang
#define MOTOR_PUTAR 0.0f    // ganti 180 kalo motornya kebalik
#define MOTOR_TURUN -0.50f  // naik/turunin kalo melayang atau amblas
#define MOTOR_MIRING 10.0f  // kanan-kiri: miring ke kiri pakai plus, ke kanan pakai minus
#define MOTOR_DONGAK 0.0f   // depan-belakang
static int g_bodi = 0, g_bodiInduk = 0;
static void buangBodi() {
    if (g_bodi && (native("DOES_ENTITY_EXIST", A(g_bodi)) & 0xff)) {
        native("SET_ENTITY_AS_MISSION_ENTITY", A(g_bodi), A(1), A(1));
        uint64_t h[1] = { A(g_bodi) };
        native("DELETE_ENTITY", (uint64_t)(uintptr_t)h);
    }
    if (g_bodiInduk && (native("DOES_ENTITY_EXIST", A(g_bodiInduk)) & 0xff)) native("RESET_ENTITY_ALPHA", A(g_bodiInduk));
    g_bodi = g_bodiInduk = 0;
}
static void pasangBodi() {
    if (g_bodiInduk && g_bodiInduk != g_motor) buangBodi();
    if (g_bodi && (native("DOES_ENTITY_EXIST", A(g_bodi)) & 0xff)) return;
    int h = native("GET_HASH_KEY", S("ghost_rider"));
    if (!(native("IS_MODEL_IN_CDIMAGE", A(h)) & 0xff)) return;  // DLC lama: pake motor biasa
    native("REQUEST_MODEL", A(h));
    if (!(native("HAS_MODEL_LOADED", A(h)) & 0xff)) return;
    float p[3];
    if (!posisi(g_motor, p)) return;
    g_bodi = native("CREATE_OBJECT", A(h), F(p[0]), F(p[1]), F(p[2]), A(0), A(0), A(0));
    if (!g_bodi) return;
    native("SET_ENTITY_COLLISION", A(g_bodi), A(0), A(0));
    native("ATTACH_ENTITY_TO_ENTITY", A(g_bodi), A(g_motor), A(0), F(0.0f), F(0.0f), F(MOTOR_TURUN),
           F(MOTOR_DONGAK), F(MOTOR_MIRING), F(MOTOR_PUTAR), A(0), A(0), A(0), A(0), A(2), A(1));
    g_bodiInduk = g_motor;
    native("SET_ENTITY_ALPHA", A(g_motor), A(0), A(0));  // daemon disembunyiin, rider tetep keliatan
}
static void motorNeraka(int me) {  // kebal + ban berapi
    if (!g_motor || !(native("DOES_ENTITY_EXIST", A(g_motor)) & 0xff)) { g_motor = 0; buangBodi(); return; }
    pasangBodi();
    native("SET_ENTITY_INVINCIBLE", A(g_motor), A(1));
    native("SET_ENTITY_PROOFS", A(g_motor), A(1), A(1), A(1), A(1), A(1), A(1), A(1), A(1));
    native("SET_VEHICLE_TYRES_CAN_BURST", A(g_motor), A(0));
    native("SET_VEHICLE_ENGINE_HEALTH", A(g_motor), F(1000.0f));
    native("SET_VEHICLE_PETROL_TANK_HEALTH", A(g_motor), F(1000.0f));
    native("SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE", A(me), A(naikMotor(me) ? 1 : 0));  // 1 = gak bisa jatoh
    const char* BAN[] = { "wheel_lf", "wheel_lr" };
    for (const char* nama : BAN) {
        const uint64_t in[] = { A(g_motor), A(native("GET_ENTITY_BONE_INDEX_BY_NAME", A(g_motor), S(nama))) };
        float p[3];
        if (vektor("GET_WORLD_POSITION_OF_ENTITY_BONE", in, 2, p)) { p[2] -= 0.2f; apiTaruh(p); }
    }
}

// lapisan efek jurus: tangan nyala -> gelombang api dari kaki -> pusaran di korban
static void efekJurus(int me, int now) {
    int t = now - g_efek;
    float p[3];
    if (g_efek && t < 900) {
        if (t < 450) {  // ancang-ancang: dua tangan nyala
            if (tulang(me, 57005, p)) apiTaruh(p);
            if (tulang(me, 18905, p)) apiTaruh(p);
        } else if (posisi(me, p) && !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) {
            float r = 0.5f + (t - 450) * 0.009f;
            for (int i = 0; i < 8; i++) {
                float q[3] = { p[0] + cosf(i * 0.785f) * r, p[1] + sinf(i * 0.785f) * r, p[2] - 0.95f };
                apiTaruh(q);
            }
        }
        if (posisi(me, p)) native("DRAW_LIGHT_WITH_RANGE", F(p[0]), F(p[1]), F(p[2] + 1.0f), A(255), A(140), A(20), F(9.0f), F((900 - t) * 0.018f));
    }
    int b = now - g_benturMulai;
    if (g_benturMulai && b < 700) {  // pusaran api naik di titik kena
        for (int i = 0; i < 6; i++) {
            float sudut = i * 1.047f + b * 0.012f, r = 0.9f - b * 0.0008f;
            float q[3] = { g_bentur[0] + cosf(sudut) * r, g_bentur[1] + sinf(sudut) * r, g_bentur[2] - 0.8f + b * 0.003f };
            apiTaruh(q);
        }
        native("DRAW_LIGHT_WITH_RANGE", F(g_bentur[0]), F(g_bentur[1]), F(g_bentur[2] + 0.5f), A(255), A(90), A(0), F(8.0f), F((700 - b) * 0.025f));
    }
}

// ===== Gerakan ala film =====
static bool GERAK_RANTAI(int j) { return j >= 5 && j <= 10; }
static void tutupTatap() {
    if (!g_tatap) return;
    if (native("DOES_ENTITY_EXIST", A(g_tatap)) & 0xff) native("FREEZE_ENTITY_POSITION", A(g_tatap), A(0));
    g_tatap = 0;
    tutupKamera(600);
}
// Tatapan Penebusan: cengkeram, angkat, tatap mata, gosong
static void jalanTatap(int me, int now) {
    if (!g_tatap) return;
    int t = now - g_tatapMulai;
    float p[3], v[3], depan[3];
    const uint64_t in[] = { A(me) };
    if (!(native("DOES_ENTITY_EXIST", A(g_tatap)) & 0xff) || !posisi(me, p) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, depan)) { tutupTatap(); return; }
    for (int c : {21, 22, 24, 25, 30, 31}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    g_hadap = atan2f(-depan[0], depan[1]) * 57.29578f;
    float angkat = t < 700 ? ease(t / 700.0f) * 0.35f : 0.35f;
    v[0] = p[0] + depan[0] * 0.75f; v[1] = p[1] + depan[1] * 0.75f; v[2] = p[2] + angkat;
    native("FREEZE_ENTITY_POSITION", A(g_tatap), A(1));
    native("SET_ENTITY_COORDS_NO_OFFSET", A(g_tatap), F(v[0]), F(v[1]), F(v[2]), A(0), A(0), A(0));
    native("SET_ENTITY_HEADING", A(g_tatap), F(g_hadap + 180.0f));
    static int ulang = 0;
    if (now >= ulang) { ulang = now + 900; gerak(me, "mob100@silkteam", "crush_force", 50); }
    float mata[3];
    if (tulang(me, 31086, mata)) native("DRAW_LIGHT_WITH_RANGE", F(mata[0] + depan[0] * 0.3f), F(mata[1] + depan[1] * 0.3f), F(mata[2]), A(255), A(80), A(0), F(2.0f), F(6.0f + t * 0.004f));

    if (t < 1300) kamera(p, 80.0f, 2.2f - t * 0.0004f, 0.4f, 0.4f, 45.0f);       // dari samping, keliatan dua-duanya
    else if (t < 2500) kamera(p, 35.0f, 1.1f, 0.65f, 0.65f, 30.0f);               // close up tengkorak
    else kamera(v, 155.0f, 1.2f, 0.65f, 0.6f, 30.0f);                             // close up muka korban

    if (t > 2500) {  // api rambat dari kaki ke kepala korban
        float q[3] = { v[0], v[1], v[2] - 0.9f + (t - 2500) * 0.0015f };
        apiTaruh(q);
        if (tulang(g_tatap, 24818, q)) apiTaruh(q);
    }
    if (t > 3800) {
        int korban = g_tatap;
        tutupTatap();
        native("CLEAR_PED_SECONDARY_TASK", A(me));
        native("START_ENTITY_FIRE", A(korban));
        hajar(korban, 500);
    }
}
// efek yang nyusul abis jurus dilepas
static void efekUbah(int me, int now) {
    if (!g_ubah) return;
    int t = now - g_ubah;
    float p[3];
    bool jalanKaki = !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff);
    static int tahap = 0, semburan = 0;
    if (t < 100) { tahap = 0; semburan = 0; }
    if (t >= 4000 || !posisi(me, p)) {
        g_ubah = 0; tutupKamera(0); waktuNormal();
        if (jalanKaki) native("CLEAR_PED_TASKS", A(me));
        return;
    }
    for (int k : {21, 22, 30, 31}) native("DISABLE_CONTROL_ACTION", A(0), A(k), A(1));
    float putar = t * 0.008f, u = ease(t / 2500.0f);
    if (t < 2500) {  // rantai ngurung badan, api muter naik
        if (jalanKaki && tahap == 0) { tahap = 1; gerak(me, "anim@mp_fm_event@intro", "beast_transform", 2); }
        for (int l = 0; l < 3; l++) lilit(p, 3.0f - 2.3f * u + l * 0.15f, -0.8f + l * 0.6f, 0.6f, (l % 2 ? -putar : putar));
        for (int i = 0; i < 16; i++) {
            float q[3] = { p[0] + cosf(i * 0.7f + putar * 2.0f) * (2.5f - 1.8f * u), p[1] + sinf(i * 0.7f + putar * 2.0f) * (2.5f - 1.8f * u), p[2] - 0.9f + i * 0.25f * u };
            apiTaruh(q);
        }
        if (now >= semburan) { semburan = now + 300; ptfx("exp_grd_molotov", p, 0.5f + u); camKick(0.2f + u * 0.5f, "SMALL_EXPLOSION_SHAKE"); }
        native("DRAW_LIGHT_WITH_RANGE", F(p[0]), F(p[1]), F(p[2] + 1.0f), A(255), A(40), A(0), F(15.0f), F(5.0f + 25.0f * u));
    } else {  // rantai pecah: ledakan + gelombang api
        if (tahap < 2) {
            tahap = 2;
            ptfx("exp_grd_petrol_pump", p, 2.5f);
            for (int i = 0; i < 8; i++) { float q[3] = { p[0] + cosf(i * 0.785f) * 6.0f, p[1] + sinf(i * 0.785f) * 6.0f, p[2] - 0.8f }; ledak(q, 4); api(q); }
            camKick(1.3f, "LARGE_EXPLOSION_SHAKE");
            native("SET_TIME_SCALE", F(0.3f)); g_lambat = now + 300;
        }
        float rad = 1.0f + (t - 2500) * 0.008f;
        lilit(p, rad, -0.8f, 0.0f, putar);
        for (int i = 0; i < 20; i++) { float q[3] = { p[0] + cosf(i * 0.314f) * rad, p[1] + sinf(i * 0.314f) * rad, p[2] - 0.8f }; apiTaruh(q); }
    }
    if (t < 2500) kamera(p, t * 0.072f, 3.0f, 0.9f - t * 0.0006f, 0.4f, 45.0f);  // muterin badan
    else kamera(p, 0.0f, 3.5f, -0.3f, 0.5f, 55.0f);                              // depan pas meledak
}
// efek rantai khas tiap jurus amukan
static void rantaiAmuk(int me, int jurusnya, const float* c, float u, float putar, int now) {
    int ped[16], n = sekitar(me, 25.0f, ped);
    float aku[3];
    if (!posisi(me, aku)) return;
    static int jeda = 0;
    bool sembur = now >= jeda;
    if (sembur) jeda = now + 220;
    if (jurusnya == 24 || jurusnya == 29) {  // raungan / terjang: cincin kejut melebar
        for (int l = 0; l < 2; l++) {
            float rad = 2.0f + u * (jurusnya == 24 ? 20.0f : 11.0f) - l * 1.5f;
            if (rad < 1.0f) continue;
            lilit(c, rad, -0.7f, 0.0f, l ? -putar : putar);
            for (int i = 0; i < 12; i++) { float q[3] = { c[0] + cosf(i * 0.524f) * rad, c[1] + sinf(i * 0.524f) * rad, c[2] - 0.8f }; apiTaruh(q); }
        }
    } else if (jurusnya == 26) {  // badai: cambuk rantai dari langit muter
        for (int i = 0; i < 6; i++) {
            float a = putar + i * 1.047f;
            float atas[3] = { c[0], c[1], c[2] + 12.0f }, bawah[3] = { c[0] + cosf(a) * 11.0f, c[1] + sinf(a) * 11.0f, c[2] - 0.8f };
            garis(atas, bawah); apiTaruh(bawah);
            if (sembur) ptfx("exp_grd_molotov", bawah, 1.0f);
        }
    } else if (jurusnya == 28) {  // garis kiamat: lorong rantai + ledakan jalan ke depan
        float dx = c[0] - aku[0], dy = c[1] - aku[1], pj = sqrtf(dx * dx + dy * dy) + 0.01f;
        dx /= pj; dy /= pj;
        for (int sisi = -1; sisi <= 1; sisi += 2) {
            float a[3] = { aku[0] - dy * 2.5f * sisi, aku[1] + dx * 2.5f * sisi, aku[2] - 0.6f };
            float b[3] = { a[0] + dx * 60.0f * u, a[1] + dy * 60.0f * u, a[2] };
            garis(a, b); apiTaruh(b);
        }
        float q[3] = { aku[0] + dx * 60.0f * u, aku[1] + dy * 60.0f * u, aku[2] };
        if (sembur) ptfx("exp_grd_petrol_pump", q, 2.0f);
    } else if (jurusnya == 32) {  // bombardir: meteor kecil jatuh di sasaran
        for (int i = 0; i < 8; i++) {
            float jatuh = u * 1.6f - i * 0.08f;
            if (jatuh < 0.0f || jatuh > 1.0f) continue;
            float q[3] = { c[0] + cosf(i * 2.4f) * i * 1.4f, c[1] + sinf(i * 2.4f) * i * 1.4f, c[2] + (1.0f - jatuh) * 30.0f };
            apiTaruh(q);
            if (sembur) ptfx("exp_grd_molotov", q, 1.5f);
        }
    } else {  // 25 pilar, 27 sedot, 30 angkat, 31 banting: rantai per korban
        for (int i = 0; i < n && i < 7; i++) {
            float k[3];
            if (!posisi(ped[i], k)) continue;
            lilit(k, 0.45f, -0.3f, 0.8f, putar);
            float ujung[3] = { k[0], k[1], k[2] };
            if (jurusnya == 27) memcpy(ujung, aku, sizeof(ujung));
            else if (jurusnya == 30) ujung[2] -= 6.0f;
            else ujung[2] += 10.0f;
            garis(ujung, k); apiTaruh(k);
            if (sembur && jurusnya == 25) for (int h = 0; h < 3; h++) { float q[3] = { k[0], k[1], k[2] + h * 2.5f }; ptfx("exp_grd_molotov", q, 1.4f); }
            native("START_ENTITY_FIRE", A(ped[i]));
        }
    }
}
static void efekAmuk(int me, int now) {
    efekUbah(me, now);
    int ped[16];
    if (g_badai) {  // puteran rantai & jurus amukan: tornado rantai api, ditutup ledakan
        int t = now - g_badai;
        bool puter = g_badaiJurus == 8;
        int lama = puter ? 2200 : 1400;
        float* c = g_pusatBadai;
        float u = ease((float)t / lama), putar = t * 0.012f;
        if (t < lama && !puter) rantaiAmuk(me, g_badaiJurus, c, u, putar, now);
        else if (t < lama) {
            for (int l = 0; l < 3; l++) {
                float rad = 1.5f + u * (puter ? 7.0f : 4.0f) + l * 1.2f;
                lilit(c, rad, -0.7f + l * 1.5f * u, 1.2f, l % 2 ? -putar : putar);
                for (int i = 0; i < 4; i++) {
                    float a = (l % 2 ? -putar : putar) + i * 1.571f;
                    float q[3] = { c[0] + cosf(a) * rad, c[1] + sinf(a) * rad, c[2] - 0.7f + l * 1.5f * u };
                    apiTaruh(q);
                }
            }
            int n = sekitar(me, 14.0f, ped);
            for (int i = 0; i < n && i < 4; i++) {
                float k[3];
                if (!posisi(ped[i], k)) continue;
                lilit(k, 0.45f, -0.3f, 0.8f, putar);
                native("START_ENTITY_FIRE", A(ped[i]));
                if (puter) native("SET_ENTITY_VELOCITY", A(ped[i]), F(-(k[1] - c[1]) * 2.0f), F((k[0] - c[0]) * 2.0f), F(4.0f));
            }
        } else {
            int n = sekitar(me, 16.0f, ped);
            for (int i = 0; i < n; i++) hajar(ped[i], 200);
            for (int i = 0; i < 8; i++) {
                float q[3] = { c[0] + cosf(i * 0.785f) * 8.0f, c[1] + sinf(i * 0.785f) * 8.0f, c[2] - 0.8f };
                ledak(q, puter ? 5 : 4); ptfx("exp_grd_petrol_pump", q, 1.5f);
            }
            camKick(0.9f, "LARGE_EXPLOSION_SHAKE");
            g_badai = 0;
        }
    }
    if (!g_kiamat) return;
    // 0-3s rantai melilit & angkat korban, 3-4.8s meteor raksasa turun, 4.8s DUAR, jamur nuklir sampe 9.5s
    int t = now - g_kiamat;
    float* c = g_pusatKiamat;
    float putar = t * 0.004f;
    bool jalanKaki = !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff);
    static int tahap = 0, asap = 0;
    if (t < 100) { tahap = 0; asap = 0; }
    if (t >= 9500) {
        g_kiamat = 0; hapusMeteor();
        if (jalanKaki) native("CLEAR_PED_TASKS", A(me));
        tutupKamera(0); waktuNormal();
        return;
    }
    for (int k : {21, 22, 30, 31}) native("DISABLE_CONTROL_ACTION", A(0), A(k), A(1));
    if (t < 4800) {
        if (jalanKaki && tahap == 0) { tahap = 1; gerak(me, "anim@mp_fm_event@intro", "beast_transform", 2); }
        float u = ease(t / 2800.0f);
        int batu = modelMeteor();
        native("REQUEST_MODEL", A(batu));
        for (int l = 0; l < 4; l++) lilit(c, 12.0f - 8.0f * u + l, l * 4.0f * u - 0.8f, 4.0f * u, (l % 2 ? -putar : putar) * 2.0f);
        int n = sekitar(me, 30.0f, ped);
        for (int i = 0; i < n; i++) {
            native("SET_PED_TO_RAGDOLL", A(ped[i]), A(1500), A(1500), A(0), A(0), A(0), A(0));
            native("SET_ENTITY_VELOCITY", A(ped[i]), F(0.0f), F(0.0f), F(t < 2500 ? 4.0f : 0.0f));  // digantung di udara, nunggu meteor
            float k[3];
            if (i < 8 && posisi(ped[i], k)) { garis(c, k); lilit(k, 0.45f, -0.3f, 0.8f, putar * 3.0f); }
        }
        for (int i = 0; i < 16; i++) {
            float q[3] = { c[0] + cosf(i * 0.393f + putar) * 6.0f, c[1] + sinf(i * 0.393f + putar) * 6.0f, c[2] - 0.9f + i * 0.5f * u };
            apiTaruh(q);
        }
        native("DRAW_LIGHT_WITH_RANGE", F(c[0]), F(c[1]), F(c[2] + 3.0f), A(255), A(60), A(0), F(40.0f), F(4.0f + 25.0f * u));
        if (t >= 3000) {  // meteor raksasa nyungsep miring ke tengah
            static int hujan = 0;
            if (now >= hujan) {  // hujan meteor kecil ngiringin yang gede
                hujan = now + 160;
                float a = t * 0.017f, r = 10.0f + (t % 900) * 0.02f;
                float q[3] = { c[0] + cosf(a) * r, c[1] + sinf(a) * r, c[2] - 0.5f };
                ledak(q, 4); ptfx("exp_grd_petrol_pump", q, 1.5f); api(q);
            }
            float jatuh = (t - 3000) / 1800.0f, sisa = 1.0f - jatuh * jatuh;
            float m[3] = { c[0] + 35.0f * sisa, c[1] + 20.0f * sisa, c[2] + 70.0f * sisa };
            static const float G[5][3] = { {0,0,0}, {2.2f,0.6f,0.8f}, {-1.8f,1.6f,-0.5f}, {0.4f,-2.1f,0.6f}, {-0.7f,-0.4f,2.3f} };
            for (int i = 0; i < 5; i++) {
                float q[3] = { m[0] + G[i][0], m[1] + G[i][1], m[2] + G[i][2] };
                if (!g_meteor[i] && (native("HAS_MODEL_LOADED", A(batu)) & 0xff)) {
                    g_meteor[i] = native("CREATE_OBJECT", A(batu), F(q[0]), F(q[1]), F(q[2]), A(0), A(0), A(0));
                    if (g_meteor[i]) {
                        native("SET_ENTITY_COLLISION", A(g_meteor[i]), A(0), A(0));
                        native("SET_ENTITY_LOD_DIST", A(g_meteor[i]), A(1000));
                    }
                }
                if (!g_meteor[i]) continue;
                native("SET_ENTITY_COORDS_NO_OFFSET", A(g_meteor[i]), F(q[0]), F(q[1]), F(q[2]), A(0), A(0), A(0));
                native("SET_ENTITY_ROTATION", A(g_meteor[i]), F(t * 0.2f + i * 70.0f), F(t * 0.13f + i * 40.0f), F(0.0f), A(2), A(1));
            }
            static int ekor = 0;
            if (now >= ekor) {  // bola api + ekor
                ekor = now + 90;
                for (int i = 1; i < 5; i++) { float q[3] = { m[0] + i * 2.5f, m[1] + i * 1.4f, m[2] + i * 5.0f }; ptfx("exp_grd_petrol_pump", q, 3.5f - i * 0.6f); }
            }
            native("DRAW_LIGHT_WITH_RANGE", F(m[0]), F(m[1]), F(m[2]), A(255), A(120), A(20), F(60.0f), F(30.0f));
            camKick(0.2f + jatuh * 0.5f, "SMALL_EXPLOSION_SHAKE");
        }
    } else {
        float u = ease((t - 4800) / 2000.0f), tinggi = 6.0f + 38.0f * u, lebar = 6.0f + 19.0f * u;
        if (tahap < 2) {
            tahap = 2;
            hapusMeteor();
            ledak(c, 5); ptfx("exp_grd_petrol_pump", c, 16.0f);
            for (int i = 1; i <= 10; i++) { float q[3] = { c[0], c[1], c[2] + i * 5.5f }; ptfx("exp_grd_petrol_pump", q, 6.0f + i * 0.45f); }
            for (int i = 0; i < 12; i++) {
                float a = i * 0.523599f;
                float q[3] = { c[0] + cosf(a) * 13.0f, c[1] + sinf(a) * 13.0f, c[2] - 0.7f };
                ledak(q, 5); ptfx("exp_grd_petrol_pump", q, 3.0f);
            }
            int n = sekitar(me, 40.0f, ped);
            for (int i = 0; i < n; i++) { float k[3]; if (posisi(ped[i], k)) { hajar(ped[i], 500); native("START_ENTITY_FIRE", A(ped[i])); dorong(ped[i], c, k, 70.0f); } }
            camKick(1.8f, "LARGE_EXPLOSION_SHAKE");
            native("SET_TIME_SCALE", F(0.25f));
            g_lambat = now + 500;
        }
        if (tahap >= 2 && tahap < 7 && t >= 5400 + (tahap - 2) * 500) {  // tiga gelombang susulan
            float rad = 9.0f + (tahap - 2) * 7.0f;
            for (int i = 0; i < 10; i++) {
                float q[3] = { c[0] + cosf(i * 0.628f) * rad, c[1] + sinf(i * 0.628f) * rad, c[2] - 0.8f };
                ledak(q, 5); ptfx("exp_grd_petrol_pump", q, 2.5f); api(q);
            }
            camKick(1.2f, "LARGE_EXPLOSION_SHAKE");
            tahap++;
        }
        for (int l = 0; l < 3; l++) lilit(c, 4.0f + l * 1.5f, l * tinggi / 4.0f, tinggi / 4.0f, (l % 2 ? -putar : putar) * 2.0f);
        lilit(c, lebar, tinggi - 1.0f, 2.0f, putar * 2.0f);  // mahkota rantai di kepala jamur
        for (int i = 0; i < 20; i++) {
            float q[3] = { c[0] + cosf(i * 0.314f + putar) * lebar, c[1] + sinf(i * 0.314f + putar) * lebar, c[2] + tinggi };
            apiTaruh(q);
        }
        jamurKiamat(c, c[2] - 0.9f, t - 4800, now);
        gambarJamur(c, c[2] - 0.9f, t - 4800);
        // Tiga cincin shockwave raksasa yang merambat keluar dari pusat kiamat.
        if (t >= 5000 && t < 9500) {
            float umur = (t - 5000) / 4500.0f;
            for (int r = 0; r < 3; r++) {
                float rad = 8.0f + umur * (32.0f + r * 13.0f) + r * 4.0f;
                float z = c[2] - 0.75f + r * 0.55f;
                for (int i = 0; i < 14; i++) {
                    float a = i * 0.448799f + putar * (r % 2 ? -1.0f : 1.0f);
                    float b = a + 0.448799f;
                    float x[3] = { c[0] + cosf(a) * rad, c[1] + sinf(a) * rad, z };
                    float y[3] = { c[0] + cosf(b) * rad, c[1] + sinf(b) * rad, z };
                    garis(x, y);
                }
            }
        }
        // Semburan tambahan di bawah tudung awan agar jamur terlihat berlapis.
        if (t >= 5100 && t < 9000 && now >= asap) {
            asap = now + 320;
            for (int i = 0; i < 4; i++) {
                float a = putar * 1.4f + i * 1.5708f;
                float q[3] = { c[0] + cosf(a) * lebar * 0.72f, c[1] + sinf(a) * lebar * 0.72f, c[2] + tinggi * (0.58f + 0.06f * i) };
                ptfx("exp_grd_molotov", q, 5.0f);
            }
        }
        if (now >= asap && t < 9000) {
            asap = now + 220;
            for (int i = 1; i <= 4; i++) { float q[3] = { c[0], c[1], c[2] + tinggi * i / 4.0f }; ptfx("exp_grd_petrol_pump", q, 3.0f); }
            for (int i = 0; i < 6; i++) {
                float q[3] = { c[0] + cosf(i * 1.047f - putar) * lebar * 0.7f, c[1] + sinf(i * 1.047f - putar) * lebar * 0.7f, c[2] + tinggi };
                ptfx("exp_grd_molotov", q, 4.0f);
            }
        }
        native("DRAW_LIGHT_WITH_RANGE", F(c[0]), F(c[1]), F(c[2] + tinggi), A(255), A(140), A(40), F(100.0f), F(t < 5200 ? 60.0f : 18.0f));
    }
    if (t < 1500) kamera(c, 10.0f, 3.5f - t * 0.0008f, -0.6f, 0.5f, 45.0f);            // muka Ghost Rider dari bawah
    else if (t < 3000) kamera(c, 40.0f + (t - 1500) * 0.08f, 17.0f, 4.0f, 4.0f, 60.0f);  // muter liat rantai
    else if (t < 4800) {  // sorot meteornya langsung dari jauh
        float jatuh = (t - 3000) / 1800.0f, sisa = 1.0f - jatuh * jatuh, h = g_hadap * 0.0174533f;
        float ke[3] = { c[0] + 35.0f * sisa, c[1] + 20.0f * sisa, c[2] + 70.0f * sisa };
        float dari[3] = { c[0] + sinf(h) * 40.0f, c[1] - cosf(h) * 40.0f, c[2] + 14.0f };
        kameraLihat(dari, ke, 60.0f);
    }
    else {
        float v = ease((t - 4800) / 1500.0f);
        kamera(c, 160.0f + (t - 4800) * 0.01f, 60.0f + 70.0f * v, 18.0f + 37.0f * v, 14.0f + 18.0f * v, 65.0f);
    }
}
static void efekSusul(int me, int now) {
    if (!g_susul) return;
    int t = now - g_susulMulai;
    if (g_susul == 12) {  // semburan dari mulut, ngikutin kamera
        float k[3], m[3];
        if (t > 900 || !tulang(me, 31086, k)) { g_susul = 0; return; }
        arahKamera(m);
        for (int i = 1; i <= 8; i++) {
            float j = i * 0.75f, goyang = sinf(t * 0.03f + i) * 0.04f * i;
            float q[3] = { k[0] + m[0] * j + goyang, k[1] + m[1] * j - goyang, k[2] + m[2] * j - 0.2f };
            apiTaruh(q);
        }
        static int bakar = 0;
        if (now >= bakar) {
            bakar = now + 250;
            int ped[16], n = sekitar(me, 6.0f, ped);
            for (int i = 0; i < n; i++) {
                float b[3];
                if (posisi(ped[i], b) && (b[0] - k[0]) * m[0] + (b[1] - k[1]) * m[1] > 0.0f) native("START_ENTITY_FIRE", A(ped[i]));
            }
        }
    } else if (g_susul == 13) {  // bola api berputar menuju sasaran
        float u = ease(t / 450.0f), q[3];
        if (u > 1.0f) u = 1.0f;
        for (int i = 0; i < 3; i++) q[i] = g_susulDari[i] + (g_susulKe[i] - g_susulDari[i]) * u;
        apiTaruh(q);
        for (int i = 0; i < 6; i++) {
            float c[3] = { q[0] + cosf(i * 1.047f + t * 0.02f) * 0.35f, q[1] + sinf(i * 1.047f + t * 0.02f) * 0.35f, q[2] };
            apiTaruh(c);
        }
        native("DRAW_LIGHT_WITH_RANGE", F(q[0]), F(q[1]), F(q[2]), A(255), A(100), A(0), F(8.0f), F(12.0f));
        if (u >= 1.0f) { ledak(g_susulKe, 3); g_susul = 0; }
    } else if (g_susul == 16) {  // hujan meteor
        for (int i = 0; i < 8; i++) {
            float turun = (t - i * 90) / 600.0f;
            if (turun < 0.0f || turun > 1.0f) continue;
            float x = g_susulKe[0] + cosf(i * 2.4f) * (2.0f + i * 0.7f), y = g_susulKe[1] + sinf(i * 2.4f) * (2.0f + i * 0.7f);
            for (int e = 0; e < 3; e++) {  // ekor meteor
                float q[3] = { x - e * 0.4f, y, g_susulKe[2] + (1.0f - turun) * 18.0f + e * 0.9f };
                apiTaruh(q);
            }
            static int sudah = 0;
            if (t < 100) sudah = 0;
            if (turun > 0.92f && !(sudah & (1 << i))) {
                sudah |= 1 << i;
                float b[3] = { x, y, g_susulKe[2] + 0.5f };
                ledak(b, i % 2 ? 3 : 1);
            }
        }
        if (t > 1500) g_susul = 0;
    }
}
// ayunan sebelum jurus rantai keluar
static void gayaCast(int me, int now) {
    if (!g_cast) return;
    if (!GERAK_RANTAI(g_castJurus)) {
        float p[3], q[3], ka[3], ki[3];
        int j = g_castJurus, lama = g_castLama;
        float k = 1.0f - (g_cast - now) / (float)lama;
        if (k < 0.0f) k = 0.0f;
        if (!posisi(me, p) || !tulang(me, 57005, ka) || !tulang(me, 18905, ki)) return;
        apiTaruh(ka);
        if (j == 0 || j == 18) {  // pusaran api naik muterin badan
            for (int i = 0; i < 10; i++) {
                float s0 = i * 0.628f + k * 9.0f;
                q[0] = p[0] + cosf(s0) * (1.4f - k); q[1] = p[1] + sinf(s0) * (1.4f - k); q[2] = p[2] - 0.9f + k * i * 0.22f;
                apiTaruh(q);
            }
        } else if (j == 1) {  // lingkaran neraka di tanah, tempat motor nongol
            for (int i = 0; i < 14; i++) {
                q[0] = p[0] + cosf(i * 0.449f) * 2.2f * k; q[1] = p[1] + sinf(i * 0.449f) * 2.2f * k; q[2] = p[2] - 0.95f;
                apiTaruh(q);
            }
        } else if (j == 19) {  // rantai ngelilit badan terus lepas ke tangan
            lilit(p, 0.45f + k * 0.4f, 0.5f - k * 1.1f, 0.35f, k * 10.0f);
        } else if (j == 15 || j == 22) {  // loncat terus hantam tanah
            static int loncat = 0;
            if (k < 0.2f && now > loncat) { loncat = now + 1500; native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(7.0f)); }
            if (k > 0.6f) native("SET_ENTITY_VELOCITY", A(me), F(0.0f), F(0.0f), F(-12.0f));
            apiTaruh(ki);
        } else apiTaruh(ki);  // jurus tangan: dua tangan nyala
        native("DRAW_LIGHT_WITH_RANGE", F(ka[0]), F(ka[1]), F(ka[2]), A(255), A(120), A(0), F(3.0f + k * 4.0f), F(4.0f + k * 10.0f));
        return;
    }
    float h[3], depan[3];
    const uint64_t in[] = { A(me) };
    if (!tulang(me, 57005, h) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, depan)) return;
    int lama = g_castLama;
    float k = 1.0f - (g_cast - now) / (float)lama;
    if (k < 0.0f) k = 0.0f;
    if (g_castJurus == 8) {  // diputer di atas kepala, makin lebar
        float p[3];
        if (!posisi(me, p)) return;
        float r = 0.5f + k * 2.0f, s0 = k * k * 18.0f, z = p[2] + 1.2f;
        float u[3] = { p[0] + cosf(s0) * r, p[1] + sinf(s0) * r, z };
        garis(h, u);
        lilit(p, r, 1.2f, 0.0f, s0);
    } else {  // cambuk: dari belakang, lewat atas kepala, nyabet ke depan
        float sudut = 3.4f - k * 2.9f;
        float u[3] = { h[0] + depan[0] * cosf(sudut) * 3.0f, h[1] + depan[1] * cosf(sudut) * 3.0f, h[2] + sinf(sudut) * 2.5f };
        rantaiHidup(h, u, now, 0.15f, g_sisi * 0.8f, h[2] - 0.9f);
    }
}

// efek yang jalan terus
static void pasif(int me, int now) {
    float p[3], v[3];
    if (!posisi(me, p)) return;
    if (g_aura && !(g_apiKepala && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_apiKepala)) & 0xff))) {
        native("REQUEST_NAMED_PTFX_ASSET", S("core"));
        if (native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff) {
            native("USE_PARTICLE_FX_ASSET", S("core"));
            g_apiKepala = native("START_PARTICLE_FX_LOOPED_ON_PED_BONE", S("ent_amb_torch_fire"), A(me), F(0.0f), F(0.0f), F(0.05f),
                                 F(0.0f), F(0.0f), F(0.0f), A(31086), F(1.2f), A(0), A(0), A(0));
        }
    }
    if (g_aura) native("DRAW_LIGHT_WITH_RANGE", F(p[0]), F(p[1]), F(p[2] + 0.8f), A(255), A(110), A(0), F(g_amuk ? 10.0f : 5.0f), F(g_amuk ? 15.0f : 6.0f));
    native("SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER", A(native("PLAYER_ID")), F(g_amuk ? 1.49f : 1.0f));

    if (g_motorSampai) {  // panggil motor
        int h = native("GET_HASH_KEY", S("daemon"));
        native("REQUEST_MODEL", A(h));
        if (native("HAS_MODEL_LOADED", A(h)) & 0xff) {
            if (g_motor && (native("DOES_ENTITY_EXIST", A(g_motor)) & 0xff) && !naikMotor(me)) {
                native("SET_ENTITY_AS_MISSION_ENTITY", A(g_motor), A(1), A(1));
                uint64_t lama[1] = { A(g_motor) };
                native("DELETE_VEHICLE", (uint64_t)(uintptr_t)lama);
            }
            g_motor = native("CREATE_VEHICLE", A(h), F(p[0]), F(p[1]), F(p[2]), F(0.0f), A(1), A(0), A(0));
            native("SET_PED_INTO_VEHICLE", A(me), A(g_motor), A(-1));
            native("SET_MODEL_AS_NO_LONGER_NEEDED", A(h));
            ptfx("exp_grd_molotov", p, 1.5f);
            g_motorSampai = 0;
        } else if (now > g_motorSampai) g_motorSampai = 0;
    }

    int mobil = (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) ? native("GET_VEHICLE_PED_IS_IN", A(me), A(0)) : 0;
    int badan = mobil ? mobil : me;
    const uint64_t in[] = { A(badan) };
    float depan[3];
    if (!posisi(badan, p) || !vektor("GET_ENTITY_VELOCITY", in, 1, v) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, depan)) return;
    if (g_jejak && now >= g_jedaApi && v[0] * v[0] + v[1] * v[1] > 9.0f) {
        g_jedaApi = now + 150;
        float b[3] = { p[0] - depan[0] * 2.0f, p[1] - depan[1] * 2.0f, p[2] - 0.7f };
        api(b);
    }
    if ((g_tembok || naikMotor(me)) && mobil) {
        float ujung[3] = { p[0] + depan[0] * 2.5f, p[1] + depan[1] * 2.5f, p[2] }, kt[3];
        g_kenaEnt = 0;
        if (kena(mobil, p, ujung, kt) && !(g_kenaEnt && ((native("IS_ENTITY_A_PED", A(g_kenaEnt)) & 0xff) || (native("IS_ENTITY_A_VEHICLE", A(g_kenaEnt)) & 0xff))))
            native("SET_ENTITY_VELOCITY", A(mobil), F(depan[0] * 3.0f), F(depan[1] * 3.0f), F(14.0f));
    }
    if (g_air || naikMotor(me)) {
        uint64_t tinggi[1] = {0};
        float z;
        if (native("GET_WATER_HEIGHT", F(p[0]), F(p[1]), F(p[2] + 2.0f), (uint64_t)(uintptr_t)tinggi) & 0xff) {
            memcpy(&z, &tinggi[0], 4);
            if (p[2] < z + 1.0f) native("SET_ENTITY_VELOCITY", A(badan), F(v[0]), F(v[1]), F((z + 1.0f - p[2]) * 6.0f));
        }
    }
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_on = g_aura = g_jejak = g_tembok = g_air = g_amuk = false;
    g_pilih = g_asli = g_tuju = g_apiKepala = g_motor = g_motorSampai = g_jeda = g_jedaApi = 0;
    g_mulai = g_fase = g_bara = g_percik = 0;
    g_holaSampai = g_suaraPos = 0;
    g_cast = g_prop = g_propHapus = 0;
    g_nRantai = g_rantaiSampai = g_rantaiMulai = g_taliWaktu = 0;
    memset(g_obj, 0, sizeof(g_obj));
    memset(g_fx, 0, sizeof(g_fx));
    g_nApi = g_combo = g_lambat = g_efek = g_benturMulai = g_cam = g_tatap = g_tatapMulai = g_susul = g_susulMulai = 0;
    g_camNyala = false;
    g_pakai = 0;
    g_modeRantai = false;
    g_sinemaMulai = g_sinemaSampai = 0;
    g_korban = g_pegang = g_pegangMulai = g_dimensi = 0;
    g_kiamat = g_badai = g_ubah = 0;
    memset(g_meteor, 0, sizeof(g_meteor));
    g_ulur = g_ulurMulai = g_ulurLalu = g_ulurPercik = 0;
    g_tekan = g_ulurPegang = false;
    return g_call != nullptr;
}

// ===== Animasi (.ycd) dan prop dari dlc.rpf =====
struct Gerak { const char* dict; const char* siap; const char* dict2; const char* lepas; int jeda; const char* prop; };
#define MOB "mob100@silkteam"
#define RANTAI "weapons@projectile@", "throw_m_fb_stand", nullptr, nullptr, AYUNAN, "gr_chain_large"
static const Gerak GERAK[] = {  // urutan sama kayak JURUS
    { "amb@world_human_muscle_flex@arms_in_front@idle_a", "idle_a", nullptr, nullptr, 500, nullptr },             // aura: api kekumpul di badan
    { "gestures@m@standing@casual", "gesture_point", nullptr, nullptr, 900, nullptr },             // motor muncul dari api
    { "gestures@m@standing@casual", "gesture_point", nullptr, nullptr, 350, nullptr },           // jejak api
    { "gestures@m@standing@casual", "gesture_point", nullptr, nullptr, 350, nullptr },           // tembok
    { "gestures@m@standing@casual", "gesture_point", nullptr, nullptr, 350, nullptr },           // air
    { RANTAI },                                                        // cambuk
    { RANTAI },                                                        // tarik orang
    { RANTAI },                                                        // tarik mobil
    { MOB, "forcethrow", nullptr, nullptr, 500, "gr_chain_giant" },    // puteran rantai
    { RANTAI },                                                        // ayun
    { "weapons@projectile@", "throw_m_fb_stand", nullptr, nullptr, AYUNAN, "gr_chain_colossal" },
    { "gestures@m@standing@casual", "gesture_point", nullptr, nullptr, 700, nullptr },            // tatapan
    { "ghost_s4_hold", "charge_start", "ghost_s4_release", "hellfire_release", 1200, "silk_fire_beam_fx_kiml" },
    { "rcmbarry", "bar_1_attack_idle_aln", nullptr, nullptr, 600, nullptr },             // bola api
    { "melee@unarmed@streamed_core", "heavy_punch_a", nullptr, nullptr, 350, nullptr },   // tinju: pukulan berat
    { "melee@unarmed@streamed_core", "ground_attack_on_spot", nullptr, nullptr, 600, nullptr },  // hantam tanah
    { "ghost_skill4", "ghost_skill4_tahan", "ghost_skill4", "ghost_skill4_lepas", 1500, nullptr },  // hujan api
    { "gestures@m@standing@casual", "gesture_point", nullptr, nullptr, 500, nullptr },          // mobil neraka
    { "anim@mp_fm_event@intro", "beast_transform", nullptr, nullptr, 1200, nullptr },  // amukan: meraung
    { MOB, "force_ball", nullptr, nullptr, 600, nullptr },             // mode rantai: rantai lepas dari badan
    { "ghost_skill2", "chain_throw", nullptr, nullptr, 500, nullptr },  // cekik neraka
    { "ghost_skill2", "chain_throw", nullptr, nullptr, 500, nullptr },  // kendali rantai
    { MOB, "shockwaves", nullptr, nullptr, 300, nullptr },             // dimensi rantai
    { "melee@unarmed@streamed_core", "ground_attack_on_spot", nullptr, nullptr, 700, nullptr },  // meteor neraka
    // mode amukan
    { "mob100@silkteam", "shockwaves", nullptr, nullptr, 450, nullptr },
    { "mob100@silkteam", "force_ball", nullptr, nullptr, 500, nullptr },
    { "mob100@silkteam", "forcethrow", nullptr, nullptr, 450, nullptr },
    { "mob100@silkteam", "crush_force", nullptr, nullptr, 600, nullptr },
    { "mob100@silkteam", "push_forward2", nullptr, nullptr, 450, nullptr },
    { "mob100@silkteam", "push_forward", nullptr, nullptr, 250, nullptr },
    { "mob100@silkteam", "force_ball", nullptr, nullptr, 500, nullptr },
    { "mob100@silkteam", "shockwaves", nullptr, nullptr, 550, nullptr },
    { "mob100@silkteam", "forcethrow", nullptr, nullptr, 500, nullptr },
    { "mob100@silkteam", "shockwaves", nullptr, nullptr, 900, nullptr },
};
static_assert(sizeof(GERAK) / sizeof(GERAK[0]) == JUMLAH, "GERAK harus sama panjang");

static void hapusProp() {
    if (!g_prop) return;
    native("SET_ENTITY_AS_MISSION_ENTITY", A(g_prop), A(1), A(1));
    native("SET_ENTITY_VISIBLE", A(g_prop), A(0), A(0));
    uint64_t h[1] = { A(g_prop) };
    native("DELETE_ENTITY", (uint64_t)(uintptr_t)h);
    g_prop = 0;
}
static void muncul(int me, const char* model) {
    int h = native("GET_HASH_KEY", S(model));
    float p[3];
    if (!(native("HAS_MODEL_LOADED", A(h)) & 0xff) || !posisi(me, p)) return;
    hapusProp();
    g_prop = native("CREATE_OBJECT", A(h), F(p[0]), F(p[1]), F(p[2]), A(0), A(0), A(0));
    if (g_prop)  // nempel di tangan kanan
        native("ATTACH_ENTITY_TO_ENTITY", A(g_prop), A(me), A(native("GET_PED_BONE_INDEX", A(me), A(57005))),
               F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(0.0f), F(0.0f), A(0), A(0), A(0), A(0), A(2), A(1));
}
static void muat() {  // minta semua animasi & prop dari awal
    for (const Gerak& g : GERAK) {
        if (g.dict) native("REQUEST_ANIM_DICT", S(g.dict));
        if (g.dict2) native("REQUEST_ANIM_DICT", S(g.dict2));
        if (g.prop) native("REQUEST_MODEL", A(native("GET_HASH_KEY", S(g.prop))));
    }
}
static void gerak(int me, const char* dict, const char* klip, int flag) {
    if (native("HAS_ANIM_DICT_LOADED", S(dict)) & 0xff)
        native("TASK_PLAY_ANIM", A(me), S(dict), S(klip), F(12.0f), F(-3.0f), A(-1), A(flag), F(0.0f), A(0), A(0), A(0));
}

// ===== Sinematik jurus: kamera ancang-ancang -> hitstop -> kamera lepas =====
// jurus gede doang yang pake kamera, toggle & mode rantai enggak biar tetep enak dimainin
static bool jurusGede(int j) { return j == 18 || j == 24 || j == 28 || j == 32 || j == 8 || j == 10 || j == 12 || j == 13 || j == 15 || j == 16 || j == 23; }
static void mulaiSinema(int me, int now, int lama) {
    const uint64_t in[] = { A(me) };
    uint64_t out[8] = {0};
    if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&g_hadap, &out[0], 4);
    g_sinemaMulai = now;
    g_sinemaSampai = now + lama + 700;
    native("SET_TIME_SCALE", F(0.5f));
    g_lambat = now + 200;
}
static void sinema(int me, int now) {
    if (!g_sinemaSampai) return;
    float p[3];
    if (now >= g_sinemaSampai || !posisi(me, p)) { g_sinemaSampai = 0; tutupKamera(0); return; }
    int t = now - g_sinemaMulai;
    if (g_cast) kamera(p, 35.0f + t * 0.06f, 3.0f - t * 0.001f, 0.3f, 0.3f, 45.0f);  // ancang-ancang: muter mendekat
    else kamera(p, -30.0f, 4.5f, 0.9f, 0.2f, 60.0f);                                  // lepas: mundur, liat dampaknya
}

// gerakan lanjutan pas jurus lepas: badan atas doang, sekali main (gak loop)
static void animLepas(int me, int j) {
    const char* D = "melee@unarmed@streamed_core";
    const char* klip = nullptr;
    if ((j >= 5 && j <= 7) || j == 9 || j == 17 || j == 20 || j == 21) klip = "heavy_punch_b";  // sentak / tarik
    else if (j == 8 || j == 10 || j == 13 || j == 24 || j == 28 || j == 29) klip = "heavy_punch_a";  // hantam
    if (!klip || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) || !(native("HAS_ANIM_DICT_LOADED", S(D)) & 0xff)) return;
    native("TASK_PLAY_ANIM", A(me), S(D), S(klip), F(12.0f), F(-3.0f), A(700), A(48), F(0.0f), A(0), A(0), A(0));
    float tangan[3];
    if (tulang(me, 57005, tangan)) ptfx("exp_grd_molotov", tangan, 0.35f);
    if (tulang(me, 18905, tangan)) ptfx("exp_grd_molotov", tangan, 0.25f);
}

// ===== Tinju Api: gerakan tangan dari animasi PC_GR_ChargePunch + PC_GR_UpperCut =====
// per frame: tangan kanan (kanan, depan, atas), tangan kiri, maju badan - dalam cm dari pinggul
static const short TINJU[2][21][7] = {
{{21,-56,77,11,7,62,0},{22,-57,76,12,5,63,0},{24,-58,76,13,3,63,0},{23,-61,73,13,0,64,0},{2,-72,63,5,-9,68,-2},{-27,-72,48,-12,-14,69,-4},{-7,-58,62,-5,6,72,8},{55,27,58,4,60,39,120},{-12,96,26,-28,47,49,353},{-60,58,-4,-49,30,47,460},{-3,61,13,-40,25,57,510},{26,30,26,-37,21,58,540},{33,-1,27,-24,32,61,544},{36,-8,25,-14,27,66,547},{42,-8,25,-7,23,68,547},{47,-4,25,-4,19,69,547},{48,1,24,-2,17,69,545},{47,5,22,-2,15,70,543},{43,9,19,-2,13,71,541},{39,12,16,-2,11,71,542},{35,14,14,-2,8,72,543}},
{{-37,-30,4,7,-24,57,0},{-18,-42,26,21,0,67,5},{16,-29,58,46,30,42,16},{42,-6,14,20,61,18,74},{18,78,10,-16,47,44,109},{-21,37,85,-23,-15,68,138},{-22,2,101,-10,-25,69,148},{-20,-4,101,-7,-24,70,153},{-19,-2,101,-5,-22,71,156},{-18,-2,101,-4,-21,72,160},{-18,1,101,-4,-19,72,163},{-17,6,101,-4,-16,73,168},{-14,15,101,-4,-12,75,172},{-12,28,97,-4,-7,75,177},{-6,47,82,-5,-2,76,181},{17,51,59,-3,0,76,185},{44,26,39,1,2,76,189},{47,12,30,3,4,74,192},{42,12,22,2,4,73,195},{34,15,16,0,6,72,197},{32,15,14,-1,7,72,198}}
};
static void jalanTinju(int me, int now) {
    if (!g_tinju) return;
    int t = now - g_tinju;
    bool kendaraan = native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff;
    if (t >= 2000 || kendaraan) { g_tinju = 0; return; }
    for (int c : {21, 22, 30, 31}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    int sesi = t < 1100 ? 0 : 1;  // 0 = pukulan isi tenaga, 1 = uppercut
    float u = (sesi ? (t - 1100) / 900.0f : t / 1100.0f) * 19.999f;
    int i = (int)u;
    float k = u - i, v[7];
    for (int j = 0; j < 7; j++) v[j] = (TINJU[sesi][i][j] * (1.0f - k) + TINJU[sesi][i + 1][j] * k) * 0.01f;
    float pinggul[3], f[3];
    const uint64_t in[] = { A(me) };
    if (!tulang(me, 11816, pinggul) || !vektor("GET_ENTITY_FORWARD_VECTOR", in, 1, f)) return;
    float kepalan[2][3];
    for (int tangan = 0; tangan < 2; tangan++) {
        const float* w = v + tangan * 3;
        float* q = kepalan[tangan];
        q[0] = pinggul[0] + f[1] * w[0] + f[0] * w[1];
        q[1] = pinggul[1] - f[0] * w[0] + f[1] * w[1];
        q[2] = pinggul[2] + w[2];
        // 4 = lengan kanan, 3 = lengan kiri
        native("SET_IK_TARGET", A(me), A(tangan ? 3 : 4), A(0), A(0), F(q[0]), F(q[1]), F(q[2]), A(0), A(80), A(80));
        apiTaruh(q);
    }
    // badan nerjang ikutin maju di animasi
    float laju = (TINJU[sesi][i + 1][6] - TINJU[sesi][i][6]) * 0.01f / ((sesi ? 900.0f : 1100.0f) / 20000.0f);
    if (laju > 14.0f) laju = 14.0f;
    if (laju > 1.0f) native("SET_ENTITY_VELOCITY", A(me), F(f[0] * laju), F(f[1] * laju), F(-1.0f));

    static int tahap = 0, mulai = 0;
    if (mulai != g_tinju) { mulai = g_tinju; tahap = 0; }
    const char* D = "melee@unarmed@streamed_core";
    bool kena1 = tahap == 0 && t >= 400, kena2 = tahap == 1 && t >= 1250;
    if (!kena1 && !kena2) return;
    tahap++;
    if (native("HAS_ANIM_DICT_LOADED", S(D)) & 0xff)  // badan tetep gerak walau IK gak didukung
        native("TASK_PLAY_ANIM", A(me), S(D), S(kena1 ? "heavy_punch_a" : "heavy_punch_b"), F(12.0f), F(-3.0f), A(700), A(48), F(0.0f), A(0), A(0), A(0));
    float p[3], q[3];
    if (!posisi(me, p)) return;
    int ped[16], n = sekitar(me, 4.0f, ped);
    for (int x = 0; x < n; x++) {
        if (!posisi(ped[x], q) || (q[0] - p[0]) * f[0] + (q[1] - p[1]) * f[1] < 0.0f) continue;
        hajar(ped[x], kena1 ? 60 : 80);
        native("START_ENTITY_FIRE", A(ped[x]));
        if (kena1) dorong(ped[x], p, q, 16.0f);
        else native("SET_ENTITY_VELOCITY", A(ped[x]), F(f[0] * 3.0f), F(f[1] * 3.0f), F(16.0f));  // uppercut: mental ke atas
    }
    ptfx("exp_grd_molotov", kepalan[0], 0.9f);
    native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(kena1 ? 0.3f : 0.45f));
}

// serang -> animasi siap -> (jeda) -> efek jurus keluar
static void pakai(int me, int now) {
    const Gerak& g = GERAK[g_pilih];
    if (g_pilih != 19) g_efek = now;
    if (!g.dict || g_pilih == 14 || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) { jurus(me, now); return; }
    hadapBidik(me);
    if (!strcmp(g.dict, LEMPAR_DICT)) animLempar(me);  // combo
    else gerak(me, g.dict, g.siap, 2);
    g_castJurus = g_pilih;
    int lama = g_pilih == 8 ? 900 : g.jeda;  // puteran rantai butuh ancang-ancang
    g_cast = now + lama;
    g_castLama = lama;
    g_jeda = now + lama + 600;
    if (jurusGede(g_pilih)) mulaiSinema(me, now, lama);
}
static void jalanCast(int me, int now) {
    if (g_propHapus && now >= g_propHapus) { g_propHapus = 0; hapusProp();
        if (!g_ulur && !g_ulurPegang && !(native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) native("CLEAR_PED_TASKS", A(me)); }
    if (!g_cast || now < g_cast) return;
    g_cast = 0;
    const Gerak& g = GERAK[g_castJurus];
    if (g.dict2) gerak(me, g.dict2, g.lepas, 0);
    if (g.prop) muncul(me, g.prop);
    int dipilih = g_pilih;
    g_pilih = g_castJurus;
    jurus(me, now);
    g_pilih = dipilih;
    animLepas(me, g_castJurus);
    if (jurusGede(g_castJurus)) {  // hitstop pas jurus keluar
        native("SET_TIME_SCALE", F(0.1f));
        g_lambat = now + 60;
    }
    float kaki[3];
    if (posisi(me, kaki)) {
        for (int i = 0; i < 6; i++) {
            float q[3] = { kaki[0] + cosf(i * 1.047f) * 1.4f, kaki[1] + sinf(i * 1.047f) * 1.4f, kaki[2] - 0.9f };
            ptfx("exp_grd_molotov", q, 0.35f);
        }
        native("DRAW_LIGHT_WITH_RANGE", F(kaki[0]), F(kaki[1]), F(kaki[2]), A(255), A(90), A(0), F(10.0f), F(18.0f));
        native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(0.2f));
    }
    if (now < g_rantaiSampai) hapusProp();  // biar gak dobel
    g_propHapus = now + 900;
}

// HP (27) 2x = berubah. Bidik (25) = ganti jurus. Serang (24) = pake jurus
EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int me = native("PLAYER_PED_ID"), now = native("GET_GAME_TIMER");
    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));
    native("REQUEST_ANIM_DICT", S(SAKIT));
    native("REQUEST_ANIM_DICT", S(NGAMUK));
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    static int ketukPertama = 0;  // HP 2x dalam 0,6 detik = berubah / normal
    bool dobel = false;
    if (!g_mulai && (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27)) & 0xff)) {
        dobel = ketukPertama && now - ketukPertama < 600;
        ketukPertama = dobel ? 0 : now;
    }
    if (dobel) {
        if (g_on) berubah(me, now);  // balik normal: langsung
        else { g_mulai = now; g_fase = g_percik = 0; kebal(me, 1); bunyiHola(now); }
    }
    teksHola(now);
    jagaKamera(me, now);
    if ((g_on || g_mulai) && (native("IS_ENTITY_DEAD", A(me), A(0)) & 0xff)) {
        if (g_mulai) { g_mulai = 0; tegak(me); tutupKamera(0); }
        waktuNormal();
        kebal(me, 0);
        if (g_on) berubah(me, now);
        return;
    }
    if (!g_mulai && !g_tatap && !g_sinemaSampai && !g_dimensi && !g_kiamat && !g_ubah) tutupKamera(0);
    // Jangan memotong cinematic aktif dengan timeout pendek.
    // Saat semua cinematic selesai, blok di atas memaksa gameplay camera aktif.
    if (!g_camNyala && g_cam && now >= g_lepasSampai) {  // baru dihancurin setelah bener-bener lepas
        native("SET_CAM_ACTIVE", A(g_cam), A(0));
        native("DESTROY_CAM", A(g_cam), A(0));
        g_cam = 0;
    }
    static bool bersih = false;  // sekali: lepas kamera nyangkut sisa versi lama
    if (!bersih) { bersih = true; native("RENDER_SCRIPT_CAMS", A(0), A(0), A(0), A(1), A(0), A(0)); native("DESTROY_ALL_CAMS", A(0)); }
    if (proses(me, now)) return;
    skin(now);
    if (!g_on) { if (g_lambat) waktuNormal(); g_cast = g_propHapus = 0; hapusProp(); hapusRantai(); return; }
    static int muatTerakhir = 0;
    if (now - muatTerakhir > 1000) { muatTerakhir = now; muat(); }
    me = native("PLAYER_PED_ID");
    kebal(me, 1);
    for (int c : {24, 25, 140, 141, 142}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(25)) & 0xff) g_pilih = (g_pilih + 1) % (g_amuk ? JUMLAH : JUMLAH_BIASA);
    if (!g_amuk && g_pilih >= JUMLAH_BIASA) g_pilih = 18;
    if (g_amuk) {  // badan nyala + cahaya denyut selama ngamuk
        static int bara_ = 0;
        float b[3];
        if (now >= bara_) {
            bara_ = now + 200;
            for (int tul : { 24818, 57005, 18905 }) if (tulang(me, tul, b)) ptfx("exp_grd_molotov", b, 0.2f);
        }
        if (posisi(me, b)) native("DRAW_LIGHT_WITH_RANGE", F(b[0]), F(b[1]), F(b[2] + 0.5f), A(255), A(40), A(0), F(12.0f), F(8.0f + 6.0f * fabsf(sinf(now * 0.008f))));
    }
    bool serang = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(24)) & 0xff;
    bool tahan = native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff;
    if (g_modeRantai && g_pilih == 19 && (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) {  // tombol serang kendaraan juga dipake
        native("DISABLE_CONTROL_ACTION", A(0), A(69), A(1));
        serang = serang || (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(69)) & 0xff);
        tahan = tahan || (native("IS_DISABLED_CONTROL_PRESSED", A(0), A(69)) & 0xff);
    }
    if (tombolUlur(me, now, serang, tahan)) {}  // mode rantai
    else if (serang && g_pegang == 2) { lempar(); g_jeda = now + 500; }  // serang lagi = lepas, korban terbang
    else if (serang && now >= g_jeda && !g_cast && !g_tatap) pakai(me, now);
    jalanCast(me, now);
    sinema(me, now);
    if (g_lambat && now >= g_lambat) waktuNormal();
    g_pakai = g_nApi = 0;
    g_sisaApi = 0;
    g_maju[0] = g_maju[1] = g_maju[2] = 0.0f;
    if (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff) {
        const uint64_t in[] = { A(native("GET_VEHICLE_PED_IS_IN", A(me), A(0))) };
        float laju[3], dt = 0.0f;
        uint64_t out[8] = {0};
        if (g_call("GET_FRAME_TIME", in, 0, out)) memcpy(&dt, &out[0], 4);
        if (vektor("GET_ENTITY_VELOCITY", in, 1, laju))
            for (int i = 0; i < 3; i++) g_maju[i] = laju[i] * dt;
    }
    motorNeraka(me);  // duluan biar apinya kebagian
    efekJurus(me, now);
    gambarRantai(me, now);
    gayaCast(me, now);
    jalanTatap(me, now);
    efekSusul(me, now);
    efekAmuk(me, now);
    jalanM1(me, now);
    jalanTinju(me, now);
    jalanUlur(me, now, tahan);
    jalanPegang(me, now);
    auraRantai(me, now);
    sisaRantai();
    sisaApi();
    pasif(me, now);
    if (now < g_bara && now >= g_percik) {
        g_percik = now + 250;
        diTulang(me, 24818, "exp_grd_molotov", 0.45f);
    }
    char teks[64];
    snprintf(teks, sizeof(teks), "%s  %d/%d", JURUS[g_pilih], g_pilih + 1, g_amuk ? JUMLAH : JUMLAH_BIASA);
    native("SET_TEXT_CENTRE", A(1));
    native("SET_TEXT_OUTLINE");
    tulis(teks, 0.5f, 0.89f, 0.5f);
}

EXPORT void luvhub_plugin_unload() {
    if (!g_call) return;
    buangApi();
    hapusProp();
    hapusRantai();
    tutupSuara();
    tutupTatap();
    buangBodi();
    tutupKamera(0);
    if (g_cam) {  // plugin dicopot: langsung lepas total
        native("RENDER_SCRIPT_CAMS", A(0), A(0), A(0), A(1), A(0), A(0));
        native("DESTROY_CAM", A(g_cam), A(0));
        g_cam = 0;
    }
    hapusMeteor();
    if (g_lambat) waktuNormal();
    if (g_mulai) { tegak(native("PLAYER_PED_ID")); kebal(native("PLAYER_PED_ID"), 0); tutupKamera(0); waktuNormal(); }
    if (g_on) { kebal(native("PLAYER_PED_ID"), 0); beres(native("PLAYER_PED_ID")); }
}
