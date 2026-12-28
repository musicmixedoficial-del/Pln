// Gore untuk VOFDA - dibuat ulang dari perilaku Gore.so (LuvHub)
#include <stdint.h>
#include <string.h>
#include "natives.h"   // dibuat otomatis oleh gen_natives.py

#define EXPORT extern "C" __attribute__((visibility("default")))

// Tata letak API VOFDA, dibaca dari FleecaHeists.so
struct VofdaApi {
    uint32_t version;                                     // minimal 3
    uint8_t pad[44];
    void (*invoke)(void*, uint32_t, const uint64_t*);     // +48
    void* unused;                                         // +56
    void* (*getHandler)(uint64_t);                        // +64
    const uint64_t* result;                               // +72
    const uint32_t* frame;                                // +80
};

static const VofdaApi* api = nullptr;
static int current = 0, health = 0, splashPed = 0, splashLeft = 0, startTime = 0;
static uint32_t lastFrame = 0xFFFFFFFFu;

static uint64_t A(int v)   { return (uint64_t)(int64_t)v; }
static uint64_t F(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
static uint64_t S(const char* s) { return (uint64_t)(uintptr_t)s; }
static uint64_t P(int* p)  { return (uint64_t)(uintptr_t)p; }

template <typename... T>
static int call(uint64_t hash, T... args) {
    const uint64_t in[32] = { args... };
    void* handler = api->getHandler(hash);
    if (!handler) return 0;
    api->invoke(handler, (uint32_t)sizeof...(args), in);
    return (int)(uint32_t)*api->result;
}

static void damagePack(int ped, const char* name) {
    call(APPLY_PED_DAMAGE_PACK, A(ped), S(name), F(1.0f), F(1.0f));
}

static void ragdoll(int ped, int ms) {
    call(SET_PED_TO_RAGDOLL, A(ped), A(ms), A(ms), A(0), A(0), A(0), A(0));
}

static void splash(int ped) {
    call(USE_PARTICLE_FX_ASSET, S("core"));
    // nama, ped, offset xyz, rotasi xyz, bone 39317, skala 1.5, sumbu xyz
    call(START_PARTICLE_FX_NON_LOOPED_ON_PED_BONE, S("ent_sht_blood"), A(ped),
         A(0), A(0), A(0), A(0), A(0), A(0), A(39317), F(1.5f), A(0), A(0), A(0));
}

static void reset() {
    current = health = splashPed = splashLeft = startTime = 0;
    lastFrame = 0xFFFFFFFFu;
}

static void onDamage(int ped) {
    int bone = 0;
    call(GET_PED_LAST_DAMAGE_BONE, A(ped), P(&bone));
    damagePack(ped, "BigHitByVehicle");
    damagePack(ped, "SCR_Torture");

    switch (bone) {
    case 31086: case 39317:                                 // kepala, leher
        call(EXPLODE_PED_HEAD, A(ped), A(call(GET_HASH_KEY, S("WEAPON_PISTOL"))));
        call(CLEAR_ALL_PED_PROPS, A(ped));
        call(SET_PED_COMPONENT_VARIATION, A(ped), A(2), A(-1), A(0), A(0));
        damagePack(ped, "Explosion_Med");
        splashPed = ped;
        splashLeft = 90;
        break;
    case 18905: case 57005: case 28252: case 61163: case 40269: case 45509:  // tangan
        call(SET_PED_DROPS_WEAPON, A(ped));
        ragdoll(ped, 2000);
        break;
    case 58271: case 63931: case 14201: case 51826: case 36864: case 52301:  // kaki
        ragdoll(ped, 8000);
        break;
    default:                                                // badan
        damagePack(ped, "Explosion_Med");
        ragdoll(ped, 4000);
    }
    call(CLEAR_PED_LAST_DAMAGE_BONE, A(ped));
}

EXPORT void plugin_init(const VofdaApi* a) {
    api = nullptr;
    reset();
    if (a && a->version >= 3 && a->invoke && a->getHandler && a->result && a->frame) api = a;
}

EXPORT void plugin_reload() { reset(); }

EXPORT const char* plugin_status() { return api ? "Gore aktif" : "Gore: API VOFDA tidak cocok"; }

EXPORT void plugin_tick() {
    if (!api || *api->frame == lastFrame) return;
    lastFrame = *api->frame;

    int now = call(GET_GAME_TIMER);
    if (!startTime) startTime = now;
    if (now - startTime < 120000)        // kotak hijau kecil, 2 menit pertama
        call(DRAW_RECT, F(0.30f), F(0.08f), F(0.008f), F(0.0173f), A(0), A(255), A(0), A(255));

    call(REQUEST_NAMED_PTFX_ASSET, S("core"));

    if (splashLeft > 0 && call(DOES_ENTITY_EXIST, A(splashPed))) {
        if (--splashLeft % 6 == 0) splash(splashPed);
    }

    int aimed = 0;
    if (call(GET_ENTITY_PLAYER_IS_FREE_AIMING_AT, A(call(PLAYER_ID)), P(&aimed))
        && aimed && aimed != current && call(IS_ENTITY_A_PED, A(aimed))) {
        current = aimed;
        health = call(GET_ENTITY_HEALTH, A(current));
        return;
    }

    if (!current || !call(DOES_ENTITY_EXIST, A(current))) return;
    int h = call(GET_ENTITY_HEALTH, A(current));
    bool hit = h < health;
    health = h;
    if (hit) onDamage(current);
}
