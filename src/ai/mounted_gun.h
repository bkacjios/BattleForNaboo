// The mounted guns of the levels: laser and missile emplacements on turrets or moving with a path, and the "quadlsr01".
// ghidra: 133
#pragma once
#include "main/object.h"
#include "main/particle.h"
#include "main/model.h"
#include "musyx/lib.h"
#include "ai/ai.h"
#include "ai/ai_move.h"

// The level actors of the types 0x1e to 0x22 and 0x2b.
typedef struct AiGunActor {
    LevelActor head;
    AiWeaponDef weapon;         // +80
    f32 shotCone;               // +a8 of the quad: degrees in which a shot follows the target
    f32 shotTurn;               // +ac and how fast it turns
    f32 maxYaw;                 // +b0 of the quad, degrees to both sides
    f32 maxPitch;               // +b4
} AiGunActor;
RE_LAYOUT(AiGunActor, 0xb8);

// AiMountedGun.state.
enum { GUN_LOOKING = 1, GUN_ALIVE = 2, GUN_DYING = 3, GUN_WRECK = 4 };

// The object's variables (obj->mem).
typedef struct AiMountedGun {
    const AiGunActor* actor;    // +00
    AiRec* ai;                  // +04
    u8 state;                   // +08 GUN_
    u8 kind;                    // +09 AIGUN_
    u8 blasts;                  // +0a explosions left while dying
    u8 fixed;                   // +0b the missile kinds: one "Turret" node turned both ways
    u8 barrel;                  // +0c the quad's next locator group
    u8 emitterOn;               // +0d
    u8 unk_0e[2];
    SND_EMITTER em;             // +10 the sound of turning
    f32 lastYaw;                // +58
    f32 still;                  // +5c seconds without turning
    f32 radius;                 // +60
    f32 scale;                  // +64
    u8 colour[4];               // +68
    s32 group[4];               // +6c the locator groups "gn1".."gn4"
    f32 yaw;                    // +7c
    f32 pitch;                  // +80
    f32 step;                   // +84 most degrees turned in a frame; while dying the time to the next explosion
    f32 recoil;                 // +88
    ModelInstNode* node[3];     // +8c "Turret2" or "Turret", "Turret1", "Barrel"
    ModelNode* def[3];          // +98
} AiMountedGun;                 // 0xa4
RE_CHECK_LAYOUT32(__builtin_offsetof(AiMountedGun, em) == 0x10, "AiMountedGun");
RE_CHECK_LAYOUT32(__builtin_offsetof(AiMountedGun, group) == 0x6c, "AiMountedGun");
RE_CHECK_LAYOUT32(sizeof(AiMountedGun) == 0xa4, "AiMountedGun");

enum { AIGUN_LASER = 0, AIGUN_LASER_W = 1, AIGUN_MISSILE = 2, AIGUN_MISSILE_W = 3, AIGUN_QUAD = 4 };

u32 __fastcall AiGunMount_Handler(GameObj* obj, u16 msg, void* data);
void __fastcall AiGunMount_DamageEffect(const DamageMsg* hit);
void __fastcall AiGunMount_Smoke(const GameObj* obj, const AiMountedGun* g);
void __fastcall AiGunMount_Init(GameObj* obj, void* unused, void* param);
u32 __fastcall AiGunMount_Fire(GameObj* obj, s32 burst);
u8 __fastcall AiGunMount_Update(AiMountedGun* g, GameObj* obj, const FxUpdate* u);
void __thiscall AiGunMount_Look(AiMountedGun* g, f32 dt);
void __fastcall AiGunMount_Aim(AiMountedGun* g, GameObj* obj);
x87_ret __fastcall AiGunMount_Yaw(const ObjFrame* from, const HalVec3* to);
x87_ret __fastcall AiGunMount_Pitch(const ObjFrame* from, const HalVec3* to);
void __fastcall AiGunMount_TurnSound(AiMountedGun* g, const FxUpdate* u);
