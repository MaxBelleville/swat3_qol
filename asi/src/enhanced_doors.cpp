// Enhanced incremental doors, ported (Enhanced incremental_doors.cpp):
// scroll-wheel moves a single regular door in 12 steps while it is the
// Use target. All peers must run this. MSVC naked gateways rewritten as
// GAS stubs with plain symbols (our call sites, exact register/stack
// states reproduced). See notes/re/catalog/enhanced-decomp-findings.md "Doors".
#include "enhanced.h"
#include <stddef.h>
#include <string.h>
#include <mmsystem.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed int s32;
typedef signed short s16;
typedef float f32;

struct WheelVector {
    float x, y, z;
    void RotatePitch(float pitch) { typedef void(__thiscall * Fn)(void*, float); ((Fn)(uintptr_t)SWAT_FN_WHEEL_VECTOR_ROTATE_PITCH)(this, pitch); }
    void RotateYaw(float yaw) { typedef void(__thiscall * Fn)(void*, float); ((Fn)(uintptr_t)SWAT_FN_WHEEL_VECTOR_ROTATE_YAW)(this, yaw); }
};
struct WheelClient {
    void Send(int kind, const void* data, int size, int extra, int length, int reliable) {
        typedef void(__thiscall * Fn)(void*, int, const void*, int, int, int, int);
        ((Fn)(uintptr_t)SWAT_FN_WHEEL_CLIENT_SEND)(this, kind, data, size, extra, length, reliable);
    }
};
struct WheelGame {
    u8 pad[0x4D4];
    WheelClient* client;
    u8 gap[0x530 - 0x4D8];
    int paused;
    u8 gap2[0x73C - 0x534];
    u8* dialogs;
};
static WheelGame* WheelGamePtr() { return *(WheelGame**)(uintptr_t)SWAT_G_ENGINE; }

static int s_doorsEnabled = -1;
static int s_doorSpeed = -1;
static int s_pending;
static DWORD s_lastWheel;

static bool DoorsEnabled() {
    if (s_doorsEnabled < 0) {
        s_doorsEnabled = IniIntL("Gameplay.Doors", "Incremental", 1) != 0;
        Log("doors: incremental wheel %s ([Gameplay.Doors] Incremental)", s_doorsEnabled ? "on" : "off");
    }
    return s_doorsEnabled != 0;
}
static float DoorSpeed() {
    if (s_doorSpeed < 0) {
        s_doorSpeed = IniIntL("Gameplay.Doors", "Speed", 100);
        if (s_doorSpeed < 10) s_doorSpeed = 10;
        if (s_doorSpeed > 500) s_doorSpeed = 500;
        Log("doors: incremental speed %d%% ([Gameplay.Doors] Speed)", s_doorSpeed);
    }
    return s_doorSpeed / 100.0f;
}
static bool CanScroll(WheelGame* game) {
    return game && game->client && !game->paused &&
           (!game->dialogs || !*(int*)(game->dialogs + 0x38)) && DoorsEnabled();
}
static void QueueWheel(WheelGame* game, int step) {
    DWORD now = timeGetTime();
    if (!CanScroll(game)) {
        s_pending = 0;
        return;
    }
    if (now - s_lastWheel > 200) s_pending = 0;
    s_lastWheel = now;
    s_pending += step;
    if (s_pending > 12) s_pending = 12;
    if (s_pending < -12) s_pending = -12;
}

// ---- GAS gateways -----------------------------------------------------------
// These replay only the whole instructions covered by the entry jump, then
// resume the original body with its original stack/register state. They are
// entered via __fastcall function pointers (cast at the call sites), so the
// stack/register layout at stub entry is exactly the original fastcall one
// and the Enhanced asm can be used verbatim. Addresses are SWAT 3 v2.1.
extern "C" void ForwardUpStub();
extern "C" void ForwardDownStub();
extern "C" void StockOpenStub();
extern "C" void StockCloseStub();
extern "C" void StockTickStub();
extern "C" void StockClientTickStub();
asm(".text\n"
    ".globl _ForwardUpStub\n"
    "_ForwardUpStub:\n"
    "  subl $8, %esp\n"
    "  movl 12(%esp), %eax\n"
    "  movl $0x405d07, %edx\n"
    "  jmp *%edx\n"
    ".globl _ForwardDownStub\n"
    "_ForwardDownStub:\n"
    "  subl $8, %esp\n"
    "  movl 12(%esp), %eax\n"
    "  movl $0x405d77, %edx\n"
    "  jmp *%edx\n"
    ".globl _StockOpenStub\n"
    "_StockOpenStub:\n"
    "  movl %fs:0, %eax\n"
    "  movl $0x5fd306, %edx\n"
    "  jmp *%edx\n"
    ".globl _StockCloseStub\n"
    "_StockCloseStub:\n"
    "  movl %fs:0, %eax\n"
    "  movl $0x5fd5d6, %edx\n"
    "  jmp *%edx\n"
    ".globl _StockTickStub\n"
    "_StockTickStub:\n"
    "  movl %fs:0, %eax\n"
    "  movl $0x5fcb96, %edx\n"
    "  jmp *%edx\n"
    ".globl _StockClientTickStub\n"
    "_StockClientTickStub:\n"
    "  pushl $-1\n"
    "  pushl $0x6593ea\n"
    "  movl $0x5fe157, %edx\n"
    "  jmp *%edx\n");
typedef void(__fastcall * DoorGateway3)(void*, int, void*);
typedef void(__fastcall * DoorGatewayF)(void*, int, float);
static void CallForwardUp(void* self, POINT* p) { ((DoorGateway3)(uintptr_t)&ForwardUpStub)(self, 0, p); }
static void CallForwardDown(void* self, POINT* p) { ((DoorGateway3)(uintptr_t)&ForwardDownStub)(self, 0, p); }
static void CallStockOpen(void* self, int dyn) { ((DoorGateway3)(uintptr_t)&StockOpenStub)(self, 0, (void*)(uintptr_t)dyn); }
static void CallStockClose(void* self, int dyn) { ((DoorGateway3)(uintptr_t)&StockCloseStub)(self, 0, (void*)(uintptr_t)dyn); }
static void CallStockTick(void* self, float dt) { ((DoorGatewayF)(uintptr_t)&StockTickStub)(self, 0, dt); }
static void CallStockClientTick(void* self, float dt) { ((DoorGatewayF)(uintptr_t)&StockClientTickStub)(self, 0, dt); }

static void __thiscall DoorsWheelUp(void* selfPtr, POINT* point) {
    QueueWheel(WheelGamePtr(), 1);
    CallForwardUp(selfPtr, point);
}
static void __thiscall DoorsWheelDown(void* selfPtr, POINT* point) {
    QueueWheel(WheelGamePtr(), -1);
    CallForwardDown(selfPtr, point);
}

// PATCH: SWAT3 0x0042f2a0
static void __cdecl DoorsWheelSendInput(const WheelVector* pos, int actions, float pitch, float heading,
                                        u16 item, u8 strength, u16 index, u16 generation) {
    int steps = s_pending;
    s_pending = 0;
    DoorsEnabled();
    WheelGame* game = WheelGamePtr();
    if (!game->client) return;
#pragma pack(push, 1)
    struct WheelInput {
        WheelVector position;
        int actions;
        float pitch, heading;
        u8 item, wheel, strength;
        u16 index, generation;
    };
#pragma pack(pop)
    WheelInput packet;
    packet.position = *pos;
    packet.actions = actions;
    packet.pitch = pitch;
    packet.heading = heading;
    packet.item = (u8)item;
    packet.wheel = (u8)(item >> 8);
    packet.strength = strength;
    packet.index = index;
    packet.generation = generation;
    // ApplyLocalClientInput zero-extends the item byte. OnClientInput
    // consumes only the low byte. Preserve the highlighted entity handle.
    if (steps && timeGetTime() - s_lastWheel <= 200 && CanScroll(game))
        packet.wheel = (u8)(0x80 + steps);
    if (steps)
        Log("doors: send steps=%d age=%d wire=%x target=%d/%d", steps,
            (int)(timeGetTime() - s_lastWheel), packet.wheel, index, generation);
    game->client->Send(0x59, &packet, sizeof(packet), 0, 0, packet.wheel != 0);
}

struct WheelNetField {
    u32 vtable;
    void* owner;
    u8 metadata[8];
    u32 value;
    void Dirty() { typedef void(__thiscall * Fn)(void*); ((Fn)(uintptr_t)SWAT_FN_WHEEL_NET_FIELD_DIRTY)(this); }
    void Assign(u32 n) {
        if (value == n) return;
        if (owner) Dirty();
        value = n;
    }
};

// Reserve the upper three bytes of the replicated 32-bit spawn flags only
// on doors with stock low-byte flags. The angle uses 240 units per arc.
// State 5 lets AI and ordinary Use explicitly open an interrupted door.
enum { WheelTag = 0x6D000000, Steps = 12, Units = 240, Held = 255 };
struct WheelDoor {
    u32 vtable;
    u8 pad[0x10C - 4];
    float angle;
    u8 gap1[0x13C - 0x110];
    float velocity;
    u8 gap2[0x3F4 - 0x140];
    WheelNetField flags;
    u8 gap3[0x41C - 0x408];
    float limit;
    u8 gap4[0x434 - 0x420];
    float speed;
    u8 gap5[0x4A4 - 0x438];
    u8 state;
    u8 gap6[0x530 - 0x4A5];
    u8 locked;
    u8 gap7[0x5F4 - 0x531];
    const char* pair;
    bool Tagged() const { return (flags.value & 0xFF000000u) == WheelTag; }
    void Release() { flags.Assign(flags.value & 255); }
    void Publish(int goal, int actual) {
        flags.Assign(WheelTag | ((u32)goal << 16) | ((u32)actual << 8) | (flags.value & 255));
    }
    void SetAngle(float v) { typedef void(__thiscall * Fn)(void*, float); ((Fn)(uintptr_t)SWAT_FN_WHEEL_DOOR_SET_ANGLE)(this, v); }
    void SetState(int v) { typedef void(__thiscall * Fn)(void*, int); ((Fn)(uintptr_t)SWAT_FN_WHEEL_DOOR_SET_STATE)(this, v); }
    void Physics(float dt) { typedef void(__thiscall * Fn)(void*, float); ((Fn)(uintptr_t)SWAT_FN_WHEEL_DOOR_PHYSICS)(this, dt); }
};
static_assert(offsetof(WheelDoor, pair) == 0x5F4, "door pair offset");
static_assert(offsetof(WheelDoor, flags) == 0x3F4, "door flags offset");
static_assert(offsetof(WheelDoor, speed) == 0x434, "door speed offset");
static bool StillUsable(WheelDoor* door);

// PATCH: SWAT3 0x005fd300
static void __thiscall DoorsOpen(void* selfPtr, int dynamic) {
    WheelDoor* self = (WheelDoor*)selfPtr;
    if (self->Tagged()) self->Release();
    CallStockOpen(self, dynamic);
}
// PATCH: SWAT3 0x005fd5d0
static void __thiscall DoorsClose(void* selfPtr, int dynamic) {
    WheelDoor* self = (WheelDoor*)selfPtr;
    if (self->Tagged()) {
        self->Release();
        // Stock close ignores a repeated non-dynamic close in state 5.
        if (self->state == 5 && !dynamic) {
            self->velocity = -self->speed;
            return;
        }
    }
    CallStockClose(self, dynamic);
}

static void DoorHold(WheelDoor* self) {
    int actual = (int)((self->flags.value >> 8) & 255);
    self->velocity = 0;
    if (self->angle <= 0 || self->angle >= self->limit) {
        self->Release();
        self->SetState(self->angle <= 0 ? 1 : 2);
    } else {
        self->Publish(Held, actual);
    }
    Log("doors: stopped door=%x position=%d/240", (unsigned)self, actual);
}

static void DoorNudge(WheelDoor* self, int steps) {
    if (self->locked || (self->flags.value & 0x40) || (self->pair && *self->pair)) return;
    if (!(self->limit > 0 && self->speed > 0)) return;
    int goal, actual;
    if (self->Tagged() && self->state == 5) {
        goal = (int)((self->flags.value >> 16) & 255);
        actual = (int)((self->flags.value >> 8) & 255);
        if (goal == Held) {
            if (steps > 0) {
                goal = 0;
                while (goal < Steps - 1 && self->limit * (goal + 1) / Steps <= self->angle) ++goal;
            } else {
                goal = Steps;
                while (goal > 1 && self->limit * (goal - 1) / Steps >= self->angle) --goal;
            }
        }
    } else {
        if (self->flags.value > 255 || (self->state != 1 && self->state != 2)) return;
        goal = self->state == 1 ? 0 : Steps;
        actual = goal * (Units / Steps);
    }
    int next = goal + steps;
    if (next < 0) next = 0;
    if (next > Steps) next = Steps;
    if (next == goal) return;
    if (self->state == 1) {
        CallStockOpen(self, 0);
        if (self->state != 3) return;
    }
    self->velocity = 0;
    self->SetState(5);
    self->Publish(next, actual);
    Log("doors: accepted door=%x goal=%d/12 position=%d/240", (unsigned)self, next, actual);
}

// PATCH: SWAT3 0x005fcb90
static void __thiscall DoorsTick(void* selfPtr, float dt) {
    WheelDoor* self = (WheelDoor*)selfPtr;
    if (!self->Tagged() || self->state != 5) {
        if (self->Tagged()) self->Release();
        u8 before = self->state;
        CallStockTick(self, dt);
        if (before != self->state)
            Log("doors: host door=%x state=%d->%d", (unsigned)self, before, self->state);
        return;
    }
    int goal = (int)((self->flags.value >> 16) & 255);
    if (goal == Held) {
        self->velocity = 0;
        self->Physics(dt);
        return;
    }
    float target = goal == Steps ? self->limit : self->limit * goal / Steps;
    if (self->angle != target && !StillUsable(self)) {
        DoorHold(self);
        self->Physics(dt);
        return;
    }
    float travel = self->speed * dt * 0.4f * DoorSpeed();
    float next = self->angle;
    bool moving = next != target;
    if (next < target) {
        next += travel;
        if (next > target) next = target;
    } else if (next > target) {
        next -= travel;
        if (next < target) next = target;
    }
    self->velocity = 0;
    self->Physics(dt);
    if (next != self->angle) self->SetAngle(next);
    if ((goal == 0 && self->angle <= 0) || (goal == Steps && self->angle >= self->limit)) {
        self->Release();
        self->SetState(goal == 0 ? 1 : 2);
        return;
    }
    int actual = (int)((self->flags.value >> 8) & 255);
    float units = self->angle * Units / self->limit;
    while (actual < Units && actual + 0.5f < units) ++actual;
    while (actual > 0 && actual - 0.5f > units) --actual;
    self->Publish(goal, actual);
    if (moving && self->angle == target)
        Log("doors: host door=%x reached goal=%d/12 position=%d/240", (unsigned)self, goal, actual);
}

struct WheelSound {
    void Stop() { typedef void(__thiscall * Fn)(void*); ((Fn)(uintptr_t)SWAT_FN_WHEEL_SOUND_STOP)(this); }
};

// PATCH: SWAT3 0x005fe150
static void __thiscall DoorsClientTick(void* selfPtr, float dt) {
    WheelDoor* self = (WheelDoor*)selfPtr;
    u8 previous = *((u8*)self + 0x4B8);
    if (previous != self->state && previous && !(previous == 7 && self->Tagged()))
        Log("doors: client door=%x state=%d->%d flags=%x angleBits=%x", (unsigned)self, previous, self->state, self->flags.value, *(u32*)&self->angle);
    if (self->vtable != SWAT_VT_WHEEL_DOOR || !self->Tagged() || self->state != 5) {
        CallStockClientTick(self, dt);
        return;
    }
    if (*((u8*)self + 0x4B8) != 7)
        ((WheelSound*)((u8*)self + 0x610))->Stop();
    self->velocity = 0;
    self->SetAngle(self->limit * (int)((self->flags.value >> 8) & 255) / Units);
    self->state = 7;
    CallStockClientTick(self, dt);
    self->state = 5;
}

struct WheelActor {
    u8 pad[0xA54];
    s16 health;
    u8 gap[0xA7C - 0xA56];
    u8 clientId;
    void GetEye(WheelVector* out) { typedef void(__thiscall * Fn)(void*, void*); ((Fn)(uintptr_t)SWAT_FN_WHEEL_ACTOR_GET_EYE)(this, out); }
    void Input(WheelVector pos, int actions, float pitch, float heading, u8 item,
               u8 strength, u16 index, u16 generation) {
        typedef void(__thiscall * Fn)(void*, float, float, float, int, float, float, int, int, int, int);
        ((Fn)(uintptr_t)SWAT_FN_WHEEL_ACTOR_INPUT)(this, pos.x, pos.y, pos.z, actions, pitch, heading, item, strength, index, generation);
    }
};
struct WheelIterator {
    u32 storage[6];
    void Init(int a, int b) { typedef void(__thiscall * Fn)(void*, int, int); ((Fn)(uintptr_t)SWAT_FN_WHEEL_ITERATOR_INIT)(this, a, b); }
    WheelActor* Next(const char* type) {
        typedef void*(__thiscall * Fn)(void*, const char*);
        return (WheelActor*)((Fn)(uintptr_t)SWAT_FN_WHEEL_ITERATOR_NEXT)(this, type);
    }
};
struct WheelHit {
    u32 data[10];
    WheelDoor* entity;
    u32 extra;
};
// TraceAim (619060) always queries the client's entity list. Use the same
// short ray against the server list, ignoring the player who sent the input.
static WheelDoor* TraceDoor(WheelActor* actor, float heading, float pitch) {
    WheelVector start, end;
    end.x = 0; end.y = 0; end.z = 72.0f;
    actor->GetEye(&start);
    end.RotatePitch(pitch);
    end.RotateYaw(heading);
    end.x += start.x;
    end.y += start.y;
    end.z += start.z;
    WheelHit hit;
    typedef void(__cdecl * TraceFn)(void*, const void*, const void*, void*, int, int, int);
    WheelActor* ignore = actor;
    ((TraceFn)(uintptr_t)SWAT_FN_WHEEL_SERVER_TRACE)(&hit, &start, &end, &ignore, 1, 0x210088, 2);
    return hit.entity;
}
struct WheelHandle {
    u16 index, generation;
    void FromEntity(void* entity) { typedef void(__thiscall * Fn)(void*, void*); ((Fn)(uintptr_t)SWAT_FN_WHEEL_HANDLE_FROM_ENTITY)(this, entity); }
    void* ResolveServer() { typedef void*(__thiscall * Fn)(void*); return ((Fn)(uintptr_t)SWAT_FN_WHEEL_HANDLE_RESOLVE_SERVER)(this); }
};
// One moving door per player. Only retain generation-checked handles across
// frames. Use newer aim from ordinary input packets as well as wheel packets.
struct WheelControl {
    WheelHandle door, player;
    float heading, pitch;
    DWORD updated;
};
static WheelControl controls[256];

static bool StillUsable(WheelDoor* door) {
    WheelHandle key;
    key.FromEntity(door);
    for (int i = 0; i < 256; ++i) {
        WheelControl& c = controls[i];
        if (!c.door.generation || c.door.index != key.index || c.door.generation != key.generation) continue;
        WheelActor* actor = (WheelActor*)c.player.ResolveServer();
        if (actor && actor->clientId == i && actor->health > 0 && !door->locked &&
            timeGetTime() - c.updated <= 300 && TraceDoor(actor, c.heading, c.pitch) == door)
            return true;
        c.door.generation = 0;
        break;
    }
    return false;
}
struct WheelPeer {
    u8 pad[0x84];
    int id;
};
#pragma pack(push, 1)
struct WheelInputPacket {
    WheelVector position;
    int actions;
    float pitch, heading;
    u8 item, wheel, strength;
    u16 index, generation;
};
#pragma pack(pop)

// PATCH: SWAT3 0x0041f980
static void __thiscall DoorsReceive(void* selfPtr, WheelInputPacket* packet, int sender) {
    WheelPeer* self = (WheelPeer*)selfPtr;
    if (packet->wheel)
        Log("doors: receive wire=%x sender=%d peer=%d", packet->wheel, sender, self->id);
    if (sender != self->id) return;
    WheelIterator it;
    it.Init(0, 0);
    WheelActor* actor;
    do {
        actor = it.Next("SWT");
    } while (actor && actor->clientId != (u8)sender);
    if (!actor) {
        if (packet->wheel) Log("doors: no matching player");
        return;
    }
    actor->Input(packet->position, packet->actions, packet->pitch, packet->heading,
                 packet->item, packet->strength, packet->index, packet->generation);
    int steps = (int)packet->wheel - 0x80;
    bool scroll = steps && steps >= -Steps && steps <= Steps;
    WheelControl& control = controls[(u8)sender];
    if (!scroll && !control.door.generation) return;
    if (!DoorsEnabled()) return;
    if (control.door.generation) {
        WheelDoor* old = (WheelDoor*)control.door.ResolveServer();
        if (!old || old->vtable != SWAT_VT_WHEEL_DOOR || !old->Tagged() || old->state != 5 ||
            ((old->flags.value >> 16) & 255) == Held ||
            old->angle == old->limit * (int)((old->flags.value >> 16) & 255) / Steps) {
            control.door.generation = 0;
        } else {
            control.heading = packet->heading;
            control.pitch = packet->pitch;
            control.updated = timeGetTime();
            if (control.player.ResolveServer() != actor ||
                packet->index != control.door.index ||
                packet->generation != control.door.generation || !StillUsable(old)) {
                control.door.generation = 0;
                DoorHold(old);
            }
        }
    }
    if (!scroll) return;
    if (actor->health <= 0) {
        Log("doors: player inactive");
        return;
    }
    if (!packet->generation) {
        Log("doors: no Use target");
        return;
    }
    WheelDoor* door = TraceDoor(actor, packet->heading, packet->pitch);
    if (!door || door->vtable != SWAT_VT_WHEEL_DOOR) {
        Log("doors: aim missed regular door, hit=%x type=%x", (unsigned)door, door ? door->vtable : 0);
        return;
    }
    WheelHandle handle;
    handle.FromEntity(door);
    if (handle.index >= 4096 || handle.ResolveServer() != door) {
        Log("doors: rejected non-server door=%x", (unsigned)door);
        return;
    }
    if (handle.index != packet->index || handle.generation != packet->generation) {
        Log("doors: target mismatch trace=%d/%d input=%d/%d", handle.index, handle.generation,
            packet->index, packet->generation);
        return;
    }
    u32 before = door->flags.value;
    DoorNudge(door, steps);
    if (!door->Tagged() || before == door->flags.value) return;
    for (int i = 0; i < 256; ++i)
        if (controls[i].door.index == handle.index) controls[i].door.generation = 0;
    control.door = handle;
    control.player.FromEntity(actor);
    control.heading = packet->heading;
    control.pitch = packet->pitch;
    control.updated = timeGetTime();
}

void EnhancedInstallDoors() {
    if (!DoorsEnabled()) { Log("doors: hooks skipped (Incremental=0)"); return; }
    static const uint8_t expectUp[5] = {0x83, 0xec, 0x08, 0x8b, 0x44};       // @0x405d00
    static const uint8_t expectDown[5] = {0x83, 0xec, 0x08, 0x8b, 0x44};     // @0x405d70
    static const uint8_t expectSend[5] = {0x8b, 0x0d, 0xdc, 0x0d, 0x6c};      // @0x42f2a0
    static const uint8_t expectSEH[5] = {0x64, 0xa1, 0x00, 0x00, 0x00};       // @0x5fd300/0x5fd5d0/0x5fcb90/0x41f980
    static const uint8_t expectClient[5] = {0x6a, 0xff, 0x68, 0xea, 0x93};    // @0x5fe150
    int ok = 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_GAME_WHEEL_UP, expectUp, (void*)&DoorsWheelUp) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_GAME_WHEEL_DOWN, expectDown, (void*)&DoorsWheelDown) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_SEND_INPUT, expectSend, (void*)&DoorsWheelSendInput) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_DOOR_OPEN, expectSEH, (void*)&DoorsOpen) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_DOOR_CLOSE, expectSEH, (void*)&DoorsClose) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_DOOR_TICK, expectSEH, (void*)&DoorsTick) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_DOOR_CLIENT_TICK, expectClient, (void*)&DoorsClientTick) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_WHEEL_PEER_RECEIVE, expectSEH, (void*)&DoorsReceive) ? 1 : 0;
    Log("doors: %d/8 hooks installed", ok);
}
