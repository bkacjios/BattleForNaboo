// Voice lines of the crew, and the pause between them.
#include "re/hook.h"
#include "craft/players.h"

RE_FUNC(0x004A9AD0, void, __fastcall, Speech_Play, (u32 id, u32 priority, f32 delay, u32 arg));

void __fastcall Callouts_Init(Callouts* c)
{
    c->busy[0] = 0;
    c->busy[1] = 0;
    c->busy[2] = 0;
    c->ids[0] = 0x1ca;
    c->ids[1] = 0x1cb;
    c->ids[2] = 0x34a;
}
RE_HOOK(0x0048DCD0, Callouts_Init);

static inline void Play(Callouts* c, u32 id, u32 priority, u32 arg)
{
    Speech_Play(id, priority, 0.0f, arg);
    c->last = id;
    c->timer = 5.0f;
}

// Not the line said last.
void __thiscall Callouts_Say(Callouts* c, u32 id, u32 arg)
{
    if (id != c->last && id != 0x1b39)
        Play(c, id, 0x73, arg);
}
RE_HOOK(0x0048DD00, Callouts_Say);

// Says the line unless it is one of the three and that one has not ended.
u8 __thiscall Callouts_SayOnce(Callouts* c, u32 id, u32 arg)
{
    if (id == 0x1b39)
        return 0;
    for (int i = 0; i < 3; i++) {
        if (c->ids[i] == id) {
            if (c->busy[i] != 0)
                return 0;
            c->busy[i] = 1;
            break;
        }
    }
    Play(c, id, id == 0x1cb ? 0x78 : 0x73, arg);
    return 1;
}
RE_HOOK(0x0048DD50, Callouts_SayOnce);

void __thiscall Callouts_Ended(Callouts* c, u32 id)
{
    if (id == 0x1b39)
        return;
    for (int i = 0; i < 3; i++) {
        if (c->ids[i] == id) {
            c->busy[i] = 0;
            return;
        }
    }
}
RE_HOOK(0x0048DDF0, Callouts_Ended);

void __thiscall Callouts_Tick(Callouts* c, f32 dt)
{
    if (c->timer > 0.0f)
        c->timer -= dt;
}
RE_HOOK(0x0048DE30, Callouts_Tick);
