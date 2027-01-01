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
    native("REQUEST_NAMED_PTFX_ASSET", S("core"));
    if (!(native("HAS_NAMED_PTFX_ASSET_LOADED", S("core")) & 0xff)) return;
    native("USE_PARTICLE_FX_ASSET", S("core"));
    native("START_PARTICLE_FX_NON_LOOPED_AT_COORD", S(nama), F(p[0]), F(p[1]), F(p[2]), F(0.0f), F(0.0f), F(0.0f), F(skala), A(0), A(0), A(0));
}
static void tulis(const char* t, float x, float y, float skala) {
    native("SET_TEXT_FONT", A(4));
    native("SET_TEXT_SCALE", F(skala), F(skala));
    native("SET_TEXT_COLOUR", A(210), A(235), A(255), A(230));
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(t));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

static const char* JURUS[] = {"Aura Api", "Motor Neraka", "Jejak Api", "Naik Tembok", "Jalan di Air", "Cambuk Api",
    "Tarik Orang", "Tarik Mobil", "Puteran Rantai", "Ayun Rantai", "Rantai Meledak", "Tatapan Penebusan", "Napas Api",
    "Bola Api", "Tinju Api", "Hantam Tanah", "Hujan Api", "Mobil Neraka", "Amukan",
    "Mode Rantai", "Cekik Neraka", "Kendali Rantai", "Dimensi Rantai"};  // + Berubah = 24
static const int JUMLAH = sizeof(JURUS) / sizeof(JURUS[0]);
static bool g_on = false, g_aura = false, g_jejak = false, g_tembok = false, g_air = false, g_amuk = false;
static int g_pilih = 0, g_asli = 0, g_gantiSampai = 0, g_tuju = 0, g_apiKepala = 0, g_motor = 0, g_motorSampai = 0, g_jeda = 0, g_jedaApi = 0;

static int g_cast = 0, g_castJurus = 0, g_prop = 0, g_propHapus = 0;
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
static void hajar(int ped, int damage) {
    ikat(ped);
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

#define MAKS_API 24  // kurangin kalo patah-patah
static int g_fx[MAKS_API], g_nApi = 0;
static float g_sisaApi = 0;
static void matiApi(int i) {
    if (g_fx[i]) native("STOP_PARTICLE_FX_LOOPED", A(g_fx[i]), A(0));
    g_fx[i] = 0;
}
static void sisaApi() { for (int i = g_nApi; i < MAKS_API; i++) matiApi(i); }
static void apiTaruh(const float* p) {
    if (g_nApi >= MAKS_API) return;
    int i = g_nApi++;
    if (g_fx[i] && (native("DOES_PARTICLE_FX_LOOPED_EXIST", A(g_fx[i])) & 0xff)) {
        native("SET_PARTICLE_FX_LOOPED_OFFSETS", A(g_fx[i]), F(p[0]), F(p[1]), F(p[2]), F(0.0f), F(0.0f), F(0.0f));
        return;
    }
    g_fx[i] = 0;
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
// sambung potongan rantai dari a ke b
static void garis(const float* a, const float* b) {
    float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float pj = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (pj < 0.01f) return;
    float s = 0.7f - g_sisaApi;  // satu api tiap 0,7 m
    for (; s <= pj; s += 0.7f) {
        float q[3] = { a[0] + d[0] * s / pj, a[1] + d[1] * s / pj, a[2] + d[2] * s / pj };
        apiTaruh(q);
    }
    g_sisaApi = pj - (s - 0.7f);
    int jenis = pj < 0.2f ? 0 : (g_dimensi && pj >= 3.0f ? 2 : 1);  // julio kekecilan, cuma buat lilitan leher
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
    static const char* D[] = { LEMPAR_DICT, "mob100@silkteam", "mob100@silkteam" };
    static const char* K[] = { LEMPAR_KLIP, "push_forward2", "forcethrow" };
    int i = g_combo++ % 3;
    g_sisi = -g_sisi;
    if (!(native("HAS_ANIM_DICT_LOADED", S(D[i])) & 0xff)) i = 0;
    bool ada = native("HAS_ANIM_DICT_LOADED", S(D[i])) & 0xff;
    native("TASK_PLAY_ANIM", A(me), S(ada ? D[i] : "ghost_skill2"), S(ada ? K[i] : "chain_throw"),
           F(6.0f), F(-3.0f), A(1000), A(48), F(0.0f), A(0), A(0), A(0));
    float tangan[3];
    if (tulang(me, 57005, tangan)) ptfx("exp_grd_molotov", tangan, 0.4f);  // tangan nyala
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
    float jauh[3] = { cam[0] + m[0] * 35.0f, cam[1] + m[1] * 35.0f, cam[2] + m[2] * 35.0f };
    g_kenaEnt = 0;
    if (!kena(me, cam, jauh, t)) memcpy(t, jauh, sizeof(t));

    float d[3] = { t[0] - tangan[0], t[1] - tangan[1], t[2] - tangan[2] };
    float jarak = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 0.001f;
    float halus = dt * 18.0f;  // makin gede makin nempel ke kamera
    if (halus > 1.0f) halus = 1.0f;
    for (int i = 0; i < 3; i++) g_arah[i] += (d[i] / jarak - g_arah[i]) * halus;
    float pj = sqrtf(g_arah[0] * g_arah[0] + g_arah[1] * g_arah[1] + g_arah[2] * g_arah[2]) + 0.001f;

    if (g_ulur == 1) {
        g_panjang += 40.0f * dt;
        if (g_panjang > jarak) g_panjang = jarak;
        if (!diKendaraan) hadapBidik(me);
    } else {
        g_panjang -= 60.0f * dt;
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
// true = tombol serang dipake mode rantai
static bool tombolUlur(int me, int now, bool baru, bool tahan) {
    if (!g_modeRantai || g_pilih != 19 || g_cast) { g_tekan = false; return false; }
    static int mulaiTekan = 0;
    if (baru && !g_pegang) { g_tekan = true; mulaiTekan = now; }
    if (!g_tekan) return g_ulurPegang;
    if (!tahan) {
        g_tekan = false;
        if (now - mulaiTekan < 220 && !g_ulur) g_modeRantai = false;  // tap cepet = matiin mode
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
static void auraRantai(int me, int now) {
    float p[3], tangan[3];
    if (!posisi(me, p)) return;
    if (g_modeRantai && !g_ulur && !g_pegang && !g_dimensi && !g_prop && now >= g_rantaiSampai) {
        if (tulang(me, 57005, tangan)) {
            taliLemes(tangan, p[2] - 0.93f, now);
            static int jedaBara = 0;
            if (now >= jedaBara) { jedaBara = now + 300; ptfx("exp_grd_molotov", g_tali[NTALI - 1], 0.08f); }
        }
    }
    if (!g_dimensi) return;
    int t = now - g_dimensi;
    if (t < 4000) {
        float buka = t / 900.0f;
        if (buka > 1.0f) buka = 1.0f;
        float putar = t * 0.0012f;
        // 1. segel rantai di tanah: dua segi empat muter berlawanan
        for (int r = 0; r < 2; r++) {
            float rad = (r ? 7.0f : 4.5f) * buka, s0 = r ? -putar : putar;
            for (int i = 0; i < 4; i++) {
                float s1 = s0 + i * 1.5708f, s2 = s1 + 1.5708f;
                float x[3] = { p[0] + cosf(s1) * rad, p[1] + sinf(s1) * rad, p[2] - 0.9f };
                float y[3] = { p[0] + cosf(s2) * rad, p[1] + sinf(s2) * rad, p[2] - 0.9f };
                garis(x, y);
            }
        }
        // 2. enam pilar rantai nongol dari tanah
        float tinggi = (t - 500) * 0.009f;
        if (tinggi > 8.0f) tinggi = 8.0f;
        float puncak[6][3];
        for (int i = 0; i < 6; i++) {
            float s1 = putar * 0.5f + i * 1.0472f;
            float bawah[3] = { p[0] + cosf(s1) * 7.0f, p[1] + sinf(s1) * 7.0f, p[2] - 1.0f };
            puncak[i][0] = p[0] + cosf(s1) * 5.5f;
            puncak[i][1] = p[1] + sinf(s1) * 5.5f;
            puncak[i][2] = p[2] - 1.0f + (tinggi > 0 ? tinggi : 0);
            if (tinggi > 0) {
                garis(bawah, puncak[i]);
                if ((t / 150) % 6 == i) ptfx("exp_grd_molotov", puncak[i], 0.4f);
            }
        }
        // 3. korban dililit dan diangkat rantai dari puncak pilar
        if (t > 1400) {
            int ped[16], n = sekitar(me, 15.0f, ped);
            for (int i = 0; i < n && i < 5; i++) {
                float k[3];
                if (!posisi(ped[i], k)) continue;
                native("SET_PED_TO_RAGDOLL", A(ped[i]), A(1000), A(1000), A(0), A(0), A(0), A(0));
                native("SET_ENTITY_VELOCITY", A(ped[i]), F(0.0f), F(0.0f), F((p[2] + 2.5f - k[2]) * 3.0f));
                garis(puncak[i % 6], k);
                lilit(k, 0.35f, -0.25f, 0.5f, t * 0.008f);
            }
        }
        // 4. dua cincin miring muter di badan
        for (int r = 0; r < 2; r++) {
            float lalu[3], x[3];
            for (int i = 0; i <= 10; i++) {
                float s1 = i * 0.62832f, arah = putar * 3.0f + r * 1.5708f;
                float cx = cosf(s1) * 1.6f * buka, cy = sinf(s1) * 1.6f * buka;
                x[0] = p[0] + cx * cosf(arah) - cy * 0.7f * sinf(arah);
                x[1] = p[1] + cx * sinf(arah) + cy * 0.7f * cosf(arah);
                x[2] = p[2] + 0.1f + cy * 0.7f;
                if (i) garis(lalu, x);
                memcpy(lalu, x, sizeof(lalu));
            }
        }
        native("DRAW_LIGHT_WITH_RANGE", F(p[0]), F(p[1]), F(p[2] + 2.0f), A(255), A(70), A(0), F(18.0f), F(4.0f + 12.0f * t / 4000.0f));
        return;
    }
    g_dimensi = 0;
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < 10; i++) {
            float radius = r ? 12.0f : 6.0f;
            float b[3] = { p[0] + cosf(i * 0.628f) * radius, p[1] + sinf(i * 0.628f) * radius, p[2] };
            ledak(b, r ? 5 : 4);
        }
    int ped[16], n = sekitar(me, 20.0f, ped);
    for (int i = 0; i < n; i++) { float b[3]; if (posisi(ped[i], b)) { hajar(ped[i], 500); dorong(ped[i], p, b, 40.0f); } }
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
#include "hola_audio.h"
static const int HOLA_N = sizeof(HOLA) / sizeof(HOLA[0]);
static void* g_suara = nullptr;
static int g_suaraPos = 0, g_holaSampai = 0;

static void* aa(const char* nama) {
    static void* lib = dlopen("libaaudio.so", RTLD_NOW);
    return lib ? dlsym(lib, nama) : nullptr;
}
static int isiSuara(void*, void*, void* keluar, int32_t n) {
    short* o = (short*)keluar;
    for (int i = 0; i < n; i++) o[i] = g_suaraPos < HOLA_N ? HOLA[g_suaraPos++] : 0;
    return g_suaraPos < HOLA_N ? 0 : 1;  // 0 = lanjut, 1 = stop
}
static void tutupSuara() {
    auto tutup = (int (*)(void*))aa("AAudioStream_close");
    if (g_suara && tutup) tutup(g_suara);
    g_suara = nullptr;
}
static void bunyiHola(int now) {
    g_holaSampai = now + HOLA_N * 1000 / 22050;
    tutupSuara();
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
static void teksHola(int now) {
    if (now >= g_holaSampai) return;
    native("SET_TEXT_CENTRE", A(1));
    native("SET_TEXT_OUTLINE");
    tulis("halo bangsat", 0.5f, 0.8f, 0.6f);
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

static float g_hadap = 0;
static void tegak(int me) {
    native("FREEZE_ENTITY_POSITION", A(me), A(0));
    native("SET_ENTITY_ROTATION", A(me), F(0.0f), F(0.0f), F(g_hadap), A(2), A(1));
}

// true = lagi proses berubah
static bool proses(int me, int now) {
    if (!g_mulai) return false;
    int t = now - g_mulai;
    for (int c : {21, 22, 23, 24, 25, 30, 31, 140, 141, 142}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    if (g_fase == 0) { g_fase = 1; main_anim(me, SAKIT, "base"); }
    else if (g_fase == 1 && t > 1600) {
        g_fase = 2;
        main_anim(me, NGAMUK, "beast_transform");
        native("APPLY_PED_BLOOD", A(me), A(3), F(0.0f), F(0.0f), F(0.0f), S("wound_sheet"));
        native("APPLY_PED_BLOOD", A(me), A(4), F(0.0f), F(0.0f), F(0.0f), S("wound_sheet"));
    }
    if (g_fase == 2) {  // badan dicondongin jauh ke belakang, pelan-pelan sampe 55 derajat
        float miring = (t - 1600) * 0.09f;
        if (miring > 55.0f) miring = 55.0f;
        native("FREEZE_ENTITY_POSITION", A(me), A(1));
        native("SET_ENTITY_ROTATION", A(me), F(miring), F(0.0f), F(g_hadap), A(2), A(1));
    } else {
        const uint64_t in[] = { A(me) };
        uint64_t out[8] = {0};
        if (g_call("GET_ENTITY_HEADING", in, 1, out)) memcpy(&g_hadap, &out[0], 4);
    }
    if (now >= g_percik) {
        g_percik = now + 180;
        if (g_fase == 1 || g_fase == 2) { diTulang(me, 18905, "ent_sht_blood", 0.6f); diTulang(me, 57005, "ent_sht_blood", 0.6f); }
        if (g_fase == 2) { diTulang(me, 31086, "exp_grd_molotov", 0.35f); diTulang(me, 24818, "exp_grd_molotov", 0.5f); }
    }
    if (t > 3800) {
        g_mulai = 0;
        tegak(me);
        native("CLEAR_PED_TASKS", A(me));
        berubah(me, now);
        g_bara = now + 2500;  // api kuning oren sisa berubah, abis itu padam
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

static void berubah(int me, int now) {
    g_on = !g_on;
    buangApi();
    kebal(me, g_on);
    g_aura = g_on;
    g_jejak = g_tembok = g_air = g_amuk = false;
    g_modeRantai = false;
    g_korban = g_pegang = g_dimensi = 0;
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
    switch (g_pilih) {
    case 0: g_aura = !g_aura; if (!g_aura) buangApi(); break;
    case 1: g_motorSampai = now + 5000; break;
    case 2: g_jejak = !g_jejak; break;
    case 3: g_tembok = !g_tembok; break;
    case 4: g_air = !g_air; break;
    case 5: rantai(aku, t); if (orang) hajar(g_kenaEnt, 60); break;
    case 6: if (orang) { rantai(aku, t); hajar(g_kenaEnt, 5); dorong(g_kenaEnt, t, aku, 22.0f); } break;
    case 7: if (mobil) { rantai(aku, t); ikat(g_kenaEnt); dorong(g_kenaEnt, t, aku, 20.0f); } break;
    case 8:
        n = sekitar(me, 10.0f, ped);
        for (int i = 0; i < n; i++) { float b[3]; if (posisi(ped[i], b)) { rantai(aku, b); hajar(ped[i], 40); dorong(ped[i], aku, b, 18.0f); } }
        break;
    case 9: rantai(aku, t); dorong(me, aku, t, 40.0f); break;
    case 10: rantai(aku, t); ledak(t, 4); break;
    case 11: if (orang) { api(t); native("START_ENTITY_FIRE", A(g_kenaEnt)); hajar(g_kenaEnt, 500); } break;
    case 12:
        for (int i = 2; i <= 8; i += 2) {
            float b[3] = { aku[0] + maju[0] * i, aku[1] + maju[1] * i, aku[2] + 0.5f + maju[2] * i };
            ptfx("exp_grd_molotov", b, 0.5f);
        }
        if (orang) native("START_ENTITY_FIRE", A(g_kenaEnt));
        g_jeda = now + 200;
        break;
    case 13: ledak(t, 3); break;
    case 14:
        n = sekitar(me, 3.0f, ped);
        if (n) { float b[3]; if (posisi(ped[0], b)) { hajar(ped[0], 80); native("START_ENTITY_FIRE", A(ped[0])); dorong(ped[0], aku, b, 25.0f); ptfx("exp_grd_molotov", b, 1.0f); } }
        break;
    case 15:
        for (int i = 0; i < 8; i++) { float b[3] = { aku[0] + cosf(i * 0.785f) * 5.0f, aku[1] + sinf(i * 0.785f) * 5.0f, aku[2] - 0.8f }; ledak(b, 3); }
        g_jeda = now + 1500;
        break;
    case 16:
        for (int i = 0; i < 10; i++) { float b[3] = { t[0] + rand() % 17 - 8, t[1] + rand() % 17 - 8, t[2] + 0.5f }; ledak(b, i % 2 ? 3 : 1); }
        g_jeda = now + 2000;
        break;
    case 17:
        if (mobil) {
            native("SET_VEHICLE_COLOURS", A(g_kenaEnt), A(12), A(12));
            native("SET_ENTITY_PROOFS", A(g_kenaEnt), A(0), A(1), A(1), A(0), A(0), A(0), A(0), A(0));
            native("START_ENTITY_FIRE", A(g_kenaEnt));
        }
        break;
    case 18: g_amuk = !g_amuk; break;
    case 19: g_modeRantai = !g_modeRantai; break;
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
    case 22: g_dimensi = now; g_jeda = now + 5000; break;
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
    native("SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE", A(me), A(1));  // 1 = gak bisa jatoh
    const char* BAN[] = { "wheel_lf", "wheel_lr" };
    for (const char* nama : BAN) {
        const uint64_t in[] = { A(g_motor), A(native("GET_ENTITY_BONE_INDEX_BY_NAME", A(g_motor), S(nama))) };
        float p[3];
        if (vektor("GET_WORLD_POSITION_OF_ENTITY_BONE", in, 2, p)) { p[2] -= 0.2f; apiTaruh(p); }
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
        if (kena(mobil, p, ujung, kt)) native("SET_ENTITY_VELOCITY", A(mobil), F(depan[0] * 3.0f), F(depan[1] * 3.0f), F(14.0f));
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
    g_nApi = g_combo = g_lambat = 0;
    g_pakai = 0;
    g_modeRantai = false;
    g_korban = g_pegang = g_pegangMulai = g_dimensi = 0;
    g_ulur = g_ulurMulai = g_ulurLalu = g_ulurPercik = 0;
    g_tekan = g_ulurPegang = false;
    return g_call != nullptr;
}

// ===== Animasi (.ycd) dan prop dari dlc.rpf =====
struct Gerak { const char* dict; const char* siap; const char* dict2; const char* lepas; int jeda; const char* prop; };
#define MOB "mob100@silkteam"
#define RANTAI "weapons@projectile@", "throw_m_fb_stand", nullptr, nullptr, AYUNAN, "gr_chain_large"
static const Gerak GERAK[] = {  // urutan sama kayak JURUS
    {}, {}, {}, {}, {},
    { RANTAI },                                                        // cambuk
    { RANTAI },                                                        // tarik orang
    { RANTAI },                                                        // tarik mobil
    { MOB, "forcethrow", nullptr, nullptr, 500, "gr_chain_giant" },    // puteran rantai
    { RANTAI },                                                        // ayun
    { "weapons@projectile@", "throw_m_fb_stand", nullptr, nullptr, AYUNAN, "gr_chain_colossal" },
    { MOB, "crush_force", nullptr, nullptr, 700, nullptr },            // tatapan
    { "ghost_s4_hold", "charge_start", "ghost_s4_release", "hellfire_release", 1200, "silk_fire_beam_fx_kiml" },
    { MOB, "force_ball", nullptr, nullptr, 600, nullptr },             // bola api
    { MOB, "push_forward", nullptr, nullptr, 350, nullptr },           // tinju
    { MOB, "shockwaves", nullptr, nullptr, 600, nullptr },             // hantam tanah
    { "ghost_skill4", "ghost_skill4_tahan", "ghost_skill4", "ghost_skill4_lepas", 1500, nullptr },  // hujan api
    { MOB, "push_forward2", nullptr, nullptr, 500, nullptr },          // mobil neraka
    {},                                                                // amukan
    {},                                                                // mode rantai
    { "ghost_skill2", "chain_throw", nullptr, nullptr, 500, nullptr },  // cekik neraka
    { "ghost_skill2", "chain_throw", nullptr, nullptr, 500, nullptr },  // kendali rantai
    { MOB, "shockwaves", nullptr, nullptr, 300, nullptr },             // dimensi rantai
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
        native("TASK_PLAY_ANIM", A(me), S(dict), S(klip), F(8.0f), F(-4.0f), A(-1), A(flag), F(0.0f), A(0), A(0), A(0));
}

// serang -> animasi siap -> (jeda) -> efek jurus keluar
static void pakai(int me, int now) {
    const Gerak& g = GERAK[g_pilih];
    if (!g.dict) { jurus(me, now); return; }
    hadapBidik(me);
    if (!strcmp(g.dict, LEMPAR_DICT)) animLempar(me);  // combo
    else gerak(me, g.dict, g.siap, 2);
    g_castJurus = g_pilih;
    g_cast = now + g.jeda;
    g_jeda = now + g.jeda + 600;
}
static void jalanCast(int me, int now) {
    if (g_propHapus && now >= g_propHapus) { g_propHapus = 0; hapusProp(); if (!g_ulur && !g_ulurPegang) native("CLEAR_PED_TASKS", A(me)); }
    if (!g_cast || now < g_cast) return;
    g_cast = 0;
    const Gerak& g = GERAK[g_castJurus];
    if (g.dict2) gerak(me, g.dict2, g.lepas, 0);
    if (g.prop) muncul(me, g.prop);
    int dipilih = g_pilih;
    g_pilih = g_castJurus;
    jurus(me, now);
    g_pilih = dipilih;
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
    if (proses(me, now)) return;
    skin(now);
    if (!g_on) { if (g_lambat) waktuNormal(); g_cast = g_propHapus = 0; hapusProp(); hapusRantai(); return; }
    muat();
    me = native("PLAYER_PED_ID");
    kebal(me, 1);
    for (int c : {24, 25, 140, 141, 142}) native("DISABLE_CONTROL_ACTION", A(0), A(c), A(1));
    if (native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(25)) & 0xff) g_pilih = (g_pilih + 1) % JUMLAH;
    bool serang = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(24)) & 0xff;
    bool tahan = native("IS_DISABLED_CONTROL_PRESSED", A(0), A(24)) & 0xff;
    if (tombolUlur(me, now, serang, tahan)) {}  // mode rantai
    else if (serang && g_pegang == 2) { lempar(); g_jeda = now + 500; }  // serang lagi = lepas, korban terbang
    else if (serang && now >= g_jeda && !g_cast) pakai(me, now);
    jalanCast(me, now);
    if (g_lambat && now >= g_lambat) waktuNormal();
    g_pakai = g_nApi = 0;
    g_sisaApi = 0;
    motorNeraka(me);  // duluan biar apinya kebagian
    gambarRantai(me, now);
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
    char teks[48];
    snprintf(teks, sizeof(teks), "%d. %s", g_pilih + 1, JURUS[g_pilih]);
    tulis(teks, 0.5f, 0.9f, 0.5f);

    // cek sementara: 1 = model kebaca game, 0 = gak ada. Hapus kalo udah beres
    auto ada = [](const char* m) { return native("IS_MODEL_IN_CDIMAGE", A(native("GET_HASH_KEY", S(m)))) & 0xff; };
    char cek[64];  // ada = kedaftar, load = kebaca, obj = potongan yang kebikin
    int muat_large = native("HAS_MODEL_LOADED", A(native("GET_HASH_KEY", S("gr_chain_large")))) & 0xff;
    snprintf(cek, sizeof(cek), "skin:%d rantai ada:%d load:%d obj:%d", ada("ghostbleber"), ada("gr_chain_large"), muat_large, g_pakai);
    tulis(cek, 0.5f, 0.86f, 0.4f);
}

EXPORT void luvhub_plugin_unload() {
    if (!g_call) return;
    buangApi();
    hapusProp();
    hapusRantai();
    tutupSuara();
    if (g_lambat) waktuNormal();
    if (g_mulai) tegak(native("PLAYER_PED_ID"));
    if (g_on) kebal(native("PLAYER_PED_ID"), 0);
}
