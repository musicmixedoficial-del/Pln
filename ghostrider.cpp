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

static bool taruh(int jenis, const float* p, float ry, float rz) {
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
static bool m1Jalan(int now) { return g_m1 && now - g_m1Mulai < 300; }
static void mulaiM1(int me, int now) {
    if (g_m1 && now - g_m1Mulai < 230) return;  // jangan kecepetan
    g_m1 = (g_m1 && now - g_m1Mulai < 900) ? g_m1 % 5 + 1 : 1;  // telat = combo ngulang
    g_m1Mulai = now; g_m1Kena = false; g_rantaiSampai = 0;
    hadapBidik(me);
    // semua klip dari melee@unarmed@streamed_core, sekali main (gak loop)
    static const char* KLIP[] = { "plyr_takedown_front_slap", "heavy_punch_b", "heavy_punch_a", "kick_close_a", "ground_attack_on_spot" };
    static const float RATE[]  = { 14.0f, 13.0f, 15.0f, 12.0f, 10.0f };
    static const float BLEND[] = { -4.0f, -4.0f, -3.0f, -4.0f, -6.0f };
    static const int   DUR[]   = { 420, 430, 460, 520, 780 };
    static const int   FLAG[]  = { 48, 48, 48, 48, 0 };  // 48 = badan atas doang
    int idx = g_m1 - 1;
    const char* D = "melee@unarmed@streamed_core";
    if (native("HAS_ANIM_DICT_LOADED", S(D)) & 0xff)
        native("TASK_PLAY_ANIM", A(me), S(D), S(KLIP[idx]), F(RATE[idx]), F(BLEND[idx]), A(DUR[idx]), A(FLAG[idx]), F(0.0f), A(0), A(0), A(0));
    else animLempar(me);
    float tangan[3];
    if (tulang(me, 57005, tangan)) {
        ptfx("exp_grd_molotov", tangan, g_m1 == 5 ? 0.8f : 0.3f);
        ptfx("exp_grd_petrol_pump", tangan, g_m1 == 5 ? 0.5f : 0.15f);
    }
    if (tulang(me, 18905, tangan)) ptfx("exp_grd_molotov", tangan, 0.2f);
    float dada[3];
    if (posisi(me, dada)) native("DRAW_LIGHT_WITH_RANGE", F(dada[0]), F(dada[1]), F(dada[2] + 0.5f), A(255), A(140), A(20),
                                 F(g_m1 == 5 ? 9.0f : 5.0f), F(g_m1 == 5 ? 18.0f : 10.0f));
    native("SHAKE_GAMEPLAY_CAM", S("SMALL_EXPLOSION_SHAKE"), F(g_m1 == 5 ? 0.35f : 0.1f));
}
static void jalanM1(int me, int now) {
    if (!m1Jalan(now)) return;
    int t = now - g_m1Mulai;
    float h[3], p[3], m[3];
    if (!tulang(me, 57005, h) || !posisi(me, p)) return;
    arahKamera(m);
    const float JARAK_M1 = 7.0f;  // jangkauan M1 doang, uluran rantai tetep
    float yaw = atan2f(m[1], m[0]), k = ease(t / 220.0f);
    if (k > 1.0f) k = 1.0f;
    float s0 = yaw, jauh = JARAK_M1, naik = 0.1f;
    if (g_m1 == 1 || g_m1 == 2) {  // sabet bolak-balik, busur melebar di tengah
        s0 = yaw + (g_m1 == 1 ? -1.8f + 3.6f * k : 1.8f - 3.6f * k);
        jauh = JARAK_M1 * (0.7f + 0.3f * sinf(k * 3.14159f));
    } else if (g_m1 == 3) {  // tusuk lurus
        jauh = 1.0f + (JARAK_M1 - 1.0f) * sinf(k * 3.14159f * 0.75f);
        naik = 0.05f + 0.15f * k;
    } else if (g_m1 == 4) { s0 = yaw + k * 6.28318f; jauh = JARAK_M1 * 0.85f; }  // puter 360
    else {  // banting dari atas
        float a1 = 1.9f - 2.2f * k;
        jauh = cosf(a1) * JARAK_M1; naik = sinf(a1) * 4.0f;
    }
    float u[3] = { p[0] + cosf(s0) * jauh, p[1] + sinf(s0) * jauh, p[2] + naik };
    rantaiHidup(h, u, now, 0.08f, g_m1 == 3 || g_m1 == 5 ? 0.0f : (g_m1 == 2 ? -2.0f : 2.0f) * (1.0f - k * 0.5f), p[2] - 0.93f);
    lilit(u, 0.18f, -0.04f, 0.08f, now * 0.02f);  // kepala cambuk
    native("DRAW_LIGHT_WITH_RANGE", F(u[0]), F(u[1]), F(u[2]), A(255), A(140), A(20), F(4.0f), F(9.0f));
    if (g_m1 != 5 && t > 80 && t < 130) ptfx("exp_grd_molotov", u, 0.2f);
    if (g_m1Kena || t < 100) return;
    g_m1Kena = true;
    int ped[16], n = sekitar(me, JARAK_M1, ped);
    for (int i = 0; i < n; i++) {
        float b[3];
        if (!posisi(ped[i], b)) continue;
        float x = b[0] - p[0], y = b[1] - p[1];
        if (g_m1 != 4 && x * cosf(yaw) + y * sinf(yaw) < 0.0f) continue;  // yang di belakang aman
        hajar(ped[i], g_m1 == 5 ? 90 : (g_m1 == 3 ? 30 : 20));
        if (g_m1 >= 4) { native("START_ENTITY_FIRE", A(ped[i])); dorong(ped[i], p, b, g_m1 == 5 ? 20.0f : 15.0f); }
    }
    if (g_m1 == 5) {
        float b[3] = { p[0] + cosf(yaw) * 4.0f, p[1] + sinf(yaw) * 4.0f, p[2] - 0.8f };
        ledak(b, 3);
        ptfx("exp_grd_petrol_pump", b, 0.6f);  // sekali aja, pas kena
        for (int i = 0; i < 4; i++) {
            float q[3] = { b[0] + cosf(i * 1.571f) * 1.2f, b[1] + sinf(i * 1.571f) * 1.2f, p[2] - 0.9f };
            api(q);
        }
    }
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
static void hentikanSinematik(int halus);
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
        hentikanSinematik(0);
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
static void tutupKamera(int halus) {
    // Hard restore: paksa GTA keluar dari SEMUA scripted camera dan kembali
    // ke kamera gameplay/player. Fungsi ini sengaja tetap mengirim native walau
    // flag internal g_camNyala sudah false (flag bisa tertinggal dari jurus lain).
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
    // Tandai urutan sinematik selesai supaya tick berikutnya tidak
    // mengaktifkan lagi kamera scripted yang baru saja dimatikan.
    g_sinemaMulai = 0;
    g_sinemaSampai = 0;
    g_lepasSampai = native("GET_GAME_TIMER") + 1800;
}
// Penghenti sinematik terpusat. Efek/jurus tetap berjalan; yang dibatalkan
// hanya urutan kamera dan fokusnya. Dipakai saat selesai, gagal, atau unload.
static void hentikanSinematik(int halus) {
    g_sinemaMulai = 0;
    g_sinemaSampai = 0;
    g_camPemain = false;
    tutupKamera(halus);
    int player = native("PLAYER_PED_ID");
    if (player) {
        native("SET_FOCUS_ENTITY", A(player));
        native("ACTIVATE_GAMEPLAY_CAM");
    }
    native("CLEAR_FOCUS");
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
    (void)p; (void)fov;
    if (!KAMERA_SINEMATIK) return;
    g_camPemain = true;
    g_camWaktu = native("GET_GAME_TIMER");
    const uint64_t in[] = { A(native("PLAYER_PED_ID")) };
    uint64_t out[8] = {0};
    float hadap = g_hadap;
    if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&hadap, &out[0], 4);
    float rel = fmodf(g_hadap + sudut + 180.0f - hadap + 1080.0f, 360.0f);
    if (rel > 180.0f) rel -= 360.0f;
    float dongak = atan2f(lihat - tinggi, jarak) * 57.29578f;
    if (dongak > 45.0f) dongak = 45.0f;
    if (dongak < -45.0f) dongak = -45.0f;
    native("SET_GAMEPLAY_CAM_RELATIVE_HEADING", F(rel));
    native("SET_GAMEPLAY_CAM_RELATIVE_PITCH", F(dongak), F(1.0f));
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
        if (t > 7200) { g_mulai = 0; hentikanSinematik(0); waktuNormal(); }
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
        hentikanSinematik(900);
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
    if (g_sinemaSampai) { g_sinemaSampai = 0; hentikanSinematik(0); }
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
    case 14:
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
static void motorNeraka(int me) {  // kebal + ban berapi
    if (!g_motor || !(native("DOES_ENTITY_EXIST", A(g_motor)) & 0xff)) { g_motor = 0; return; }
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
    hentikanSinematik(600);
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
        g_ubah = 0; hentikanSinematik(0); waktuNormal();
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
        hentikanSinematik(0); waktuNormal();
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
    if (now >= g_sinemaSampai || !posisi(me, p)) { g_sinemaSampai = 0; hentikanSinematik(0); return; }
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

// serang -> animasi siap -> (jeda) -> efek jurus keluar
static void pakai(int me, int now) {
    const Gerak& g = GERAK[g_pilih];
    if (g_pilih != 19) g_efek = now;
    if (!g.dict || (native("IS_PED_IN_ANY_VEHICLE", A(me), A(0)) & 0xff)) { jurus(me, now); return; }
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
    if ((g_on || g_mulai) && (native("IS_ENTITY_DEAD", A(me), A(0)) & 0xff)) {
        if (g_mulai) { g_mulai = 0; tegak(me); hentikanSinematik(0); }
        waktuNormal();
        kebal(me, 0);
        if (g_on) berubah(me, now);
        return;
    }
    // Pulihkan kamera hanya sekali saat transisi/cinematic benar-benar selesai.
    // Jangan panggil tutupKamera setiap frame: fungsi itu mengatur ulang timer lepas.
    if (!g_mulai && !g_tatap && !g_sinemaSampai && !g_dimensi && !g_kiamat && !g_ubah &&
        (g_camNyala || g_camPemain)) hentikanSinematik(0);
    if (!g_camNyala && g_cam && now >= g_lepasSampai) {  // baru dihancurin setelah bener-bener lepas
        native("SET_CAM_ACTIVE", A(g_cam), A(0));
        native("DESTROY_CAM", A(g_cam), A(0));
        g_cam = 0;
    }
    // Tidak memakai DESTROY_ALL_CAMS: native itu dapat menghancurkan kamera
    // milik script/mod lain. Kamera milik plugin ini dibersihkan lewat g_cam.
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
    if (tombolUlur(me, now, serang, tahan)) {}  // mode rantai
    else if (serang && g_pegang == 2) { lempar(); g_jeda = now + 500; }  // serang lagi = lepas, korban terbang
    else if (serang && now >= g_jeda && !g_cast && !g_tatap) pakai(me, now);
    jalanCast(me, now);
    sinema(me, now);
    if (g_lambat && now >= g_lambat) waktuNormal();
    g_pakai = g_nApi = 0;
    g_sisaApi = 0;
    motorNeraka(me);  // duluan biar apinya kebagian
    efekJurus(me, now);
    gambarRantai(me, now);
    gayaCast(me, now);
    jalanTatap(me, now);
    efekSusul(me, now);
    efekAmuk(me, now);
    jalanM1(me, now);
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
    hentikanSinematik(0);
    if (g_cam) {  // plugin dicopot: langsung lepas total
        native("RENDER_SCRIPT_CAMS", A(0), A(0), A(0), A(1), A(0), A(0));
        native("DESTROY_CAM", A(g_cam), A(0));
        g_cam = 0;
    }
    hapusMeteor();
    if (g_lambat) waktuNormal();
    if (g_mulai) { tegak(native("PLAYER_PED_ID")); kebal(native("PLAYER_PED_ID"), 0); hentikanSinematik(0); waktuNormal(); }
    if (g_on) { kebal(native("PLAYER_PED_ID"), 0); beres(native("PLAYER_PED_ID")); }
}
