// Callouts untuk LuvHub - dinas, laporan, stop & cek identitas, backup, angkut, XP
// Ditulis ulang dari teks UnitedCallouts.so (bukan source asli). Alur & timing = perkiraan.
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

#define EXPORT extern "C" __attribute__((visibility("default")))
typedef bool (*CallNative)(const char*, const uint64_t*, int, uint64_t*);
static CallNative g_call = nullptr;

static uint64_t A(int v)         { return (uint64_t)(int64_t)v; }
static uint64_t F(float v)       { uint32_t b; memcpy(&b, &v, 4); return b; }
static uint64_t S(const char* s) { return (uint64_t)(uintptr_t)s; }
static uint64_t P(void* p)       { return (uint64_t)(uintptr_t)p; }

template <typename... T>
static int native(const char* name, T... args) {
    const uint64_t in[] = { args..., 0 };
    uint64_t out[8] = {0};
    if (!g_call || !g_call(name, in, (int)sizeof...(args), out)) return 0;
    return (int)out[0];
}

struct Vec { float x, y, z; };

static Vec vecNative(const char* name, const uint64_t* in, int n) {
    uint64_t out[8] = {0};
    Vec v = {0, 0, 0};
    if (g_call && g_call(name, in, n, out)) {
        memcpy(&v.x, &out[0], 4); memcpy(&v.y, &out[1], 4); memcpy(&v.z, &out[2], 4);
    }
    return v;
}
static Vec posOf(int e) { const uint64_t in[] = { A(e), A(1) }; return vecNative("GET_ENTITY_COORDS", in, 2); }
static float dist2d(Vec a, Vec b) { return hypotf(a.x - b.x, a.y - b.y); }

static void text(const char* s, float x, float y) {
    native("SET_TEXT_FONT", A(0));
    native("SET_TEXT_SCALE", F(0.0f), F(0.4f));
    native("SET_TEXT_COLOUR", A(255), A(255), A(255), A(255));
    native("SET_TEXT_OUTLINE");
    native("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", S("STRING"));
    native("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", S(s));
    native("END_TEXT_COMMAND_DISPLAY_TEXT", F(x), F(y), A(0));
}

enum State { IDLE, OFFER, ENROUTE, SCENE, HANDSUP, CHECKED, CUSTODY, TRANSPORT };
static State g_state = IDLE;
static bool g_duty = false, g_backupUsed = false;
static int g_timer = 0, g_last = 0, g_ped = 0, g_blip = 0, g_msgMs = 0, g_boardMs = 0;
static int g_xp = 0, g_money = 0, g_record = 0, g_drunk = 0, g_cop[2] = {0, 0};
static bool g_hostile = false;
static Vec g_spot = {0, 0, 0};
static char g_msg[160] = "";
static int g_menu = -1, g_menuMs = 0;                // -1 = menu tertutup
static bool g_wantCar = false;
static const char* MENU[] = { "Minta laporan", "Panggil mobil polisi", "Tolong warga terluka", "Obati saya", "Perbaiki mobil", "Keluar dinas", "Tutup" };
static int g_victim = 0;
static bool g_wantVictim = false;

static const char* NAMES[] = { "Andi Pratama", "Sari Wulandari", "Rudi Hartono" };
static const char* RECORDS[] = {
    "Data bersih", "SIM sudah habis masa berlaku", "Menunggak denda tilang",
    "BEBAS BERSYARAT, wajib lapor", "MELANGGAR bebas bersyarat", "Terlapor kasus penganiayaan",
    "NO LICENSE ON FILE", "SIM dicabut", "KTP atas nama orang lain", "Perintah jaga jarak aktif",
    "DILAPORKAN HILANG oleh keluarga", "WITNESS wanted for questioning", "DILAPORKAN DICURI (kendaraan)" };
static bool g_vehicle = false;
static bool mustArrest() { return g_drunk || (g_record >= 4 && g_record != 10 && g_record != 11); }
static bool mustTicket() { return g_record == 1 || g_record == 2 || g_record == 6 || g_record == 7; }
static int g_name = 0;
static const Vec STATION = {425.1f, -979.5f, 30.7f}, PRISON = {1854.0f, 2586.0f, 45.7f};

static void say(const char* m) { snprintf(g_msg, sizeof(g_msg), "%s", m); g_msgMs = 5000; }
static void dropBlip() { if (g_blip) native("REMOVE_BLIP", P(&g_blip)); g_blip = 0; }
static void routeTo(Vec v) {
    dropBlip();
    g_blip = native("ADD_BLIP_FOR_COORD", F(v.x), F(v.y), F(v.z));
    native("SET_BLIP_ROUTE", A(g_blip), A(1));
}
static void dismissCops() {
    for (int i = 0; i < 2; i++) {
        if (g_cop[i]) native("SET_PED_AS_NO_LONGER_NEEDED", P(&g_cop[i]));
        g_cop[i] = 0;
    }
}
static void reset(int wait) {
    dropBlip();
    if (g_ped) native("SET_PED_AS_NO_LONGER_NEEDED", P(&g_ped));
    g_ped = 0;
    dismissCops();
    g_backupUsed = false;
    g_state = IDLE;
    g_timer = wait;
}
static void reward(int xp, int money) {
    g_xp += xp; g_money += money;
    snprintf(g_msg, sizeof(g_msg), "Mission complete: +%d XP, $%d. Level %d.", xp, money, 1 + g_xp / 100);
    g_msgMs = 6000;
}
static void randomData() {
    // status 12 (kendaraan curian) hanya untuk pengendara
    g_record = native("GET_RANDOM_INT_IN_RANGE", A(0), A(g_vehicle ? 13 : 12));
    g_name = native("GET_RANDOM_INT_IN_RANGE", A(0), A(3));
    g_drunk = native("GET_RANDOM_INT_IN_RANGE", A(0), A(4)) == 0;
}
static void surrender(int me) {
    native("REMOVE_ALL_PED_WEAPONS", A(g_ped), A(1));
    native("CLEAR_PED_TASKS_IMMEDIATELY", A(g_ped));
    native("TASK_HANDS_UP", A(g_ped), A(-1), A(me), A(-1), A(0));
    g_state = HANDSUP;
}

static bool spawnSuspect(int me) {
    float ground = 0.0f;
    if (!native("GET_GROUND_Z_FOR_3D_COORD", F(g_spot.x), F(g_spot.y), F(g_spot.z + 50.0f),
                P(&ground), A(0), A(0))) return false;
    int model = native("GET_HASH_KEY", S("a_m_y_downtown_01"));
    native("REQUEST_MODEL", A(model));
    if (!native("HAS_MODEL_LOADED", A(model))) return false;
    g_ped = native("CREATE_PED", A(4), A(model), F(g_spot.x), F(g_spot.y), F(ground + 1.0f), F(0.0f), A(0), A(0));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    if (!g_ped) return false;

    native("SET_ENTITY_AS_MISSION_ENTITY", A(g_ped), A(1), A(1));
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_ped), A(1));
    dropBlip();
    g_blip = native("ADD_BLIP_FOR_ENTITY", A(g_ped));
    g_vehicle = false;
    randomData();
    g_hostile = native("GET_RANDOM_INT_IN_RANGE", A(0), A(2)) == 0;
    if (g_hostile) {
        native("GIVE_WEAPON_TO_PED", A(g_ped), A(native("GET_HASH_KEY", S("WEAPON_KNIFE"))), A(1), A(0), A(1));
        native("TASK_COMBAT_PED", A(g_ped), A(me), A(0), A(16));
    } else {
        native("TASK_SMART_FLEE_PED", A(g_ped), A(me), F(200.0f), A(-1), A(0), A(0));
    }
    return true;
}

static bool backup(int me) {
    int model = native("GET_HASH_KEY", S("s_m_y_cop_01"));
    native("REQUEST_MODEL", A(model));
    if (!native("HAS_MODEL_LOADED", A(model))) return false;
    int group = native("GET_PLAYER_GROUP", A(native("PLAYER_ID")));
    for (int i = 0; i < 2; i++) {
        const uint64_t in[] = { A(me), F(i ? 2.0f : -2.0f), F(-3.0f), F(0.0f) };
        Vec v = vecNative("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4);
        g_cop[i] = native("CREATE_PED", A(6), A(model), F(v.x), F(v.y), F(v.z), F(0.0f), A(0), A(0));
        if (!g_cop[i]) continue;
        native("SET_ENTITY_AS_MISSION_ENTITY", A(g_cop[i]), A(1), A(1));
        native("SET_PED_AS_GROUP_MEMBER", A(g_cop[i]), A(group));
        native("GIVE_WEAPON_TO_PED", A(g_cop[i]), A(native("GET_HASH_KEY", S("WEAPON_PISTOL"))), A(100), A(0), A(0));
    }
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    return true;
}

static bool spawnCar(int me) {
    int model = native("GET_HASH_KEY", S("police"));
    native("REQUEST_MODEL", A(model));
    if (!native("HAS_MODEL_LOADED", A(model))) return false;   // coba lagi frame berikutnya
    const uint64_t in[] = { A(me), F(3.0f), F(3.0f), F(0.0f) };
    Vec v = vecNative("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4);
    int car = native("CREATE_VEHICLE", A(model), F(v.x), F(v.y), F(v.z), F(0.0f), A(0), A(0));
    if (car) native("SET_VEHICLE_ON_GROUND_PROPERLY", A(car));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    return true;
}

// Warga terluka muncul di dekat pemain; dekati lalu tekan HP untuk menolong
static bool spawnVictim(int me) {
    int model = native("GET_HASH_KEY", S("a_f_m_downtown_01"));
    native("REQUEST_MODEL", A(model));
    native("REQUEST_ANIM_DICT", S("random@dealgonewrong"));
    if (!native("HAS_MODEL_LOADED", A(model)) || !native("HAS_ANIM_DICT_LOADED", S("random@dealgonewrong"))) return false;
    const uint64_t in[] = { A(me), F(0.0f), F(8.0f), F(0.0f) };
    Vec v = vecNative("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4);
    g_victim = native("CREATE_PED", A(4), A(model), F(v.x), F(v.y), F(v.z), F(0.0f), A(0), A(0));
    native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
    if (!g_victim) return true;
    native("SET_ENTITY_AS_MISSION_ENTITY", A(g_victim), A(1), A(1));
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_victim), A(1));
    native("TASK_PLAY_ANIM", A(g_victim), S("random@dealgonewrong"), S("idle_a"), F(8.0f), F(-8.0f),
           A(-1), A(1), F(0.0f), A(0), A(0), A(0));
    return true;
}

static void victim(int me, bool hp) {
    if (g_wantVictim && spawnVictim(me)) g_wantVictim = false;
    if (!g_victim) return;
    bool gone = !native("DOES_ENTITY_EXIST", A(g_victim)) || native("IS_PED_DEAD_OR_DYING", A(g_victim), A(1));
    float d = gone ? 999.0f : dist2d(posOf(me), posOf(g_victim));
    if (d < 2.0f) text("HP = TOLONG WARGA", 0.41f, 0.60f);
    else if (!gone) text("Ada warga terluka, dekati dia.", 0.38f, 0.60f);
    if (d < 2.0f && hp) {
        native("CLEAR_PED_TASKS", A(g_victim));
        reward(30, 75);
    } else if (!gone && d < 100.0f) return;
    native("SET_PED_AS_NO_LONGER_NEEDED", P(&g_victim));
    g_victim = 0;
}

static void menu(int dt, bool hp, bool alt) {
    g_menuMs -= dt;
    if (alt) { g_menu = (g_menu + 1) % 7; g_menuMs = 8000; }
    text("MENU  (ganti karakter = geser, HP = pilih)", 0.33f, 0.30f);
    for (int i = 0; i < 7; i++) {
        char line[48];
        snprintf(line, sizeof(line), "%s %s", i == g_menu ? ">" : "  ", MENU[i]);
        text(line, 0.42f, 0.35f + 0.04f * i);
    }
    if (hp) {
        if (g_menu == 0) { g_state = OFFER; g_timer = 20000; }
        if (g_menu == 1) g_wantCar = true;
        if (g_menu == 2 && !g_victim) g_wantVictim = true;
        if (g_menu == 3) {
            int me = native("PLAYER_PED_ID");
            native("SET_ENTITY_HEALTH", A(me), A(native("GET_ENTITY_MAX_HEALTH", A(me))), A(0));
            native("SET_PED_ARMOUR", A(me), A(100));
            say("Kamu sudah diobati.");
        }
        if (g_menu == 4) {
            int car = native("GET_VEHICLE_PED_IS_IN", A(native("PLAYER_PED_ID")), A(1));
            if (car) native("SET_VEHICLE_FIXED", A(car));
            say(car ? "Mobil sudah diperbaiki." : "Belum ada mobil.");
        }
        if (g_menu == 5) { g_duty = false; reset(0); say("Dispatch: 10-7, off duty."); }
        g_menu = -1;
    } else if (g_menuMs <= 0) g_menu = -1;
}

// Bidik warga saat tidak ada laporan = stop orang / pengendara
static void tryStop(int me) {
    int ped = 0;
    if (!native("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", A(native("PLAYER_ID")), P(&ped))) return;
    if (!ped || ped == me || !native("IS_ENTITY_A_PED", A(ped)) || native("IS_PED_DEAD_OR_DYING", A(ped), A(1))) return;
    if (dist2d(posOf(me), posOf(ped)) > 20.0f) return;

    g_ped = ped;
    native("SET_ENTITY_AS_MISSION_ENTITY", A(g_ped), A(1), A(1));
    native("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", A(g_ped), A(1));
    g_blip = native("ADD_BLIP_FOR_ENTITY", A(g_ped));
    g_vehicle = native("IS_PED_IN_ANY_VEHICLE", A(g_ped), A(0));
    randomData();
    say("Unit is conducting a stop.");
    if (g_vehicle) {
        int veh = native("GET_VEHICLE_PED_IS_IN", A(g_ped), A(0));
        native("TASK_LEAVE_VEHICLE", A(g_ped), A(veh), A(256));
        g_state = HANDSUP;
        g_boardMs = 3000;                    // tunggu turun dulu, baru angkat tangan
    } else surrender(me);
}

static void tickCallout(int dt) {
    int me = native("PLAYER_PED_ID");
    Vec my = posOf(me);
    native("DISABLE_CONTROL_ACTION", A(0), A(27), A(1));   // 27 = tombol HP
    native("DISABLE_CONTROL_ACTION", A(0), A(19), A(1));   // 19 = ganti karakter
    bool hp = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(27));
    bool alt = native("IS_DISABLED_CONTROL_JUST_PRESSED", A(0), A(19));
    if (g_timer > 0) g_timer -= dt;
    if (g_msgMs > 0) { g_msgMs -= dt; text(g_msg, 0.25f, 0.70f); }

    if (!g_duty) {
        text("GANTI KARAKTER = MASUK DINAS", 0.36f, 0.82f);
        if (alt) { g_duty = true; g_timer = 20000; say("Unit patroli masuk dinas. Delapan satu tiga, selamat bertugas."); }
        return;
    }

    char info[64];
    snprintf(info, sizeof(info), "LVL %d  XP %d  $%d", 1 + g_xp / 100, g_xp, g_money);
    text(info, 0.42f, 0.04f);

    if (g_wantCar && spawnCar(me)) g_wantCar = false;
    victim(me, hp);

    bool hasPed = g_state >= SCENE;
    if (hasPed && (!native("DOES_ENTITY_EXIST", A(g_ped)) || native("IS_PED_DEAD_OR_DYING", A(g_ped), A(1)))) {
        say("Tersangka tidak bisa diamankan.");
        reset(30000);
        return;
    }
    float d = hasPed ? dist2d(my, posOf(g_ped)) : 0.0f;
    if (hasPed && d > 300.0f) { say("Tersangka lolos."); reset(30000); return; }
    bool close = d < 2.5f;

    switch (g_state) {
    case IDLE:
        if (g_menu >= 0) { menu(dt, hp, alt); break; }
        if (alt) { g_menu = 0; g_menuMs = 8000; break; }
        text("GANTI KARAKTER = MENU", 0.40f, 0.82f);
        tryStop(me);
        if (g_state == IDLE && g_timer <= 0) { g_state = OFFER; g_timer = 20000; }
        break;

    case OFFER:
        text("Kepada unit terdekat, ada laporan dari masyarakat. Mohon konfirmasi.", 0.22f, 0.77f);
        text("HP = TERIMA   GANTI KARAKTER = TOLAK", 0.33f, 0.82f);
        if (hp) {
            const uint64_t in[] = { A(me), F(0.0f), F(150.0f), F(0.0f) };
            g_spot = vecNative("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4);
            routeTo(g_spot);
            g_state = ENROUTE;
        } else if (alt || g_timer <= 0) reset(30000);
        break;

    case ENROUTE:
        text("Delapan enam, unit kami meluncur ke lokasi.", 0.33f, 0.77f);
        text("Ikuti rute kuning di peta.", 0.40f, 0.82f);
        if (dist2d(my, g_spot) < 60.0f && spawnSuspect(me)) g_state = SCENE;
        break;

    case SCENE:
        text(g_hostile ? "Suspect is hostile! Send backup!" : "Subject is running, in pursuit!", 0.35f, 0.77f);
        if (!g_backupUsed) text("GANTI KARAKTER = BACKUP", 0.39f, 0.82f);
        if (alt && !g_backupUsed) g_backupUsed = backup(me);
        if (d < 15.0f && native("IS_PLAYER_FREE_AIMING_AT_ENTITY", A(native("PLAYER_ID")), A(g_ped))) surrender(me);
        break;

    case HANDSUP:
        if (g_boardMs > 0) { g_boardMs -= dt; if (g_boardMs <= 0) surrender(me); break; }
        text(close ? "HP = CEK KTP / SIM" : "DEKATI TARGET", 0.40f, 0.77f);
        if (close && hp) {
            char m[160];
            snprintf(m, sizeof(m), "ID: %s. Status: %s%s", NAMES[g_name], RECORDS[g_record],
                     g_drunk ? ", POSITIF ALKOHOL" : "");
            say(m);
            g_msgMs = 15000;
            g_state = CHECKED;
        }
        break;

    case CHECKED: {
        bool arrest = mustArrest();
        bool ticket = !arrest && mustTicket();
        text(arrest ? "HP = BORGOL" : ticket ? "HP = TILANG" : "HP = LEPASKAN", 0.43f, 0.77f);
        if (!arrest) text("GANTI KARAKTER = BORGOL", 0.39f, 0.82f);
        if (!close) break;
        if ((arrest && hp) || (!arrest && alt)) {
            native("CLEAR_PED_TASKS_IMMEDIATELY", A(g_ped));
            native("SET_ENABLE_HANDCUFFS", A(g_ped), A(1));
            native("TASK_FOLLOW_TO_OFFSET_OF_ENTITY", A(g_ped), A(me), F(0.0f), F(-1.0f), F(0.0f),
                   F(2.0f), A(-1), F(1.5f), A(1));
            say("Tersangka diborgol.");
            g_state = CUSTODY;
        } else if (hp) {
            if (ticket) reward(25, 100);
            else if (g_record == 10) say("Orang hilang ditemukan, keluarga sudah dikabari.");
            else if (g_record == 11) say("Saksi sudah dimintai keterangan.");
            else say("Stop completed, subject released.");
            native("CLEAR_PED_TASKS", A(g_ped));
            reset(30000);
        }
        break;
    }

    case CUSTODY: {
        int veh = native("GET_VEHICLE_PED_IS_IN", A(me), A(1));   // mobil terakhir
        if (g_boardMs > 0) {
            g_boardMs -= dt;
            if (native("IS_PED_IN_ANY_VEHICLE", A(g_ped), A(0)) || g_boardMs <= 0) {
                if (!native("IS_PED_IN_ANY_VEHICLE", A(g_ped), A(0)))
                    native("SET_PED_INTO_VEHICLE", A(g_ped), A(veh), A(2));
                g_boardMs = 0;
                routeTo(g_record == 4 ? PRISON : STATION);
                g_state = TRANSPORT;
            }
            break;
        }
        if (g_cop[0]) {                                        // petugas menjemput
            text("Dispatch: petugas jalan kaki menuju posisimu.", 0.30f, 0.77f);
            if (dist2d(posOf(g_cop[0]), posOf(g_ped)) < 2.5f || g_timer <= 0) {
                native("DELETE_PED", P(&g_ped));
                g_ped = 0;
                reward(40, 150);
                reset(30000);
            }
            break;
        }
        text("GANTI KARAKTER = PANGGIL PETUGAS", 0.34f, 0.82f);
        if (alt) {
            int model = native("GET_HASH_KEY", S("s_m_y_cop_01"));
            native("REQUEST_MODEL", A(model));
            if (!native("HAS_MODEL_LOADED", A(model))) { say("Model tidak bisa dimuat, tekan lagi."); break; }
            dismissCops();
            const uint64_t in[] = { A(me), F(0.0f), F(-12.0f), F(0.0f) };
            Vec v = vecNative("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", in, 4);
            g_cop[0] = native("CREATE_PED", A(6), A(model), F(v.x), F(v.y), F(v.z), F(0.0f), A(0), A(0));
            native("SET_MODEL_AS_NO_LONGER_NEEDED", A(model));
            if (g_cop[0]) {
                native("TASK_GO_TO_ENTITY", A(g_cop[0]), A(g_ped), A(-1), F(1.5f), F(2.0f), F(0.0f), A(0));
                g_timer = 20000;
            }
            break;
        }
        bool near = veh && dist2d(my, posOf(veh)) < 8.0f;
        text(near ? "HP = MASUKKAN KE MOBIL" : "Dekatkan mobilmu dulu (mobil terakhir yang kamu naiki).",
             0.28f, 0.77f);
        if (near && hp) {
            native("TASK_ENTER_VEHICLE", A(g_ped), A(veh), A(8000), A(2), F(1.0f), A(1), A(0));
            g_boardMs = 8000;
        }
        break;
    }

    case TRANSPORT: {
        Vec goal = g_record == 4 ? PRISON : STATION;
        text(g_record == 4 ? "Unit menuju lembaga pemasyarakatan membawa tersangka."
                           : "Unit kami menuju kantor polisi membawa tersangka.", 0.28f, 0.77f);
        if (dist2d(my, goal) < 15.0f && native("IS_PED_IN_ANY_VEHICLE", A(g_ped), A(0))) {
            native("DELETE_PED", P(&g_ped));
            g_ped = 0;
            reward(g_record == 4 ? 100 : 60, g_record == 4 ? 500 : 250);
            reset(30000);
        }
        break;
    }
    }
}

EXPORT bool luvhub_plugin_init() {
    void* lib = dlopen("libshv_ext.so", RTLD_NOW);
    if (!lib) return false;
    g_call = (CallNative)dlsym(lib, "luvhub_call_native_name");
    g_state = IDLE;
    g_duty = g_backupUsed = false;
    g_timer = g_last = g_ped = g_blip = g_msgMs = g_boardMs = g_xp = g_money = 0;
    g_cop[0] = g_cop[1] = 0;
    g_menu = -1;
    g_wantCar = g_wantVictim = false;
    g_victim = 0;
    return g_call != nullptr;
}

EXPORT void luvhub_plugin_tick() {
    if (!g_call) return;
    int now = native("GET_GAME_TIMER");
    int dt = g_last ? now - g_last : 0;
    g_last = now;
    if (dt < 0 || dt > 250) dt = 0;
    tickCallout(dt);
}

EXPORT void luvhub_plugin_unload() {
    reset(0);
    g_call = nullptr;
}
