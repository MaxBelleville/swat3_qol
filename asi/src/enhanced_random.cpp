// Enhanced random mission, ported (Enhanced random_mission.cpp): adds a
// hidden "Random" slot to the Custom and multiplayer map pickers. The
// picker table/indices stay game-owned; a distinctive mixed-case tag
// ("mIsSiOnX") carries the hidden draw through the game's own 32-byte
// name fields. GetMaps is replaced via a GAS gateway that captures the
// caller's registers (the picker dispatch keys on return addresses).
// See notes/re/catalog/enhanced-decomp-findings.md "Map picker".
#include "enhanced.h"
#include <stddef.h>
#include <string.h>
#include <mmsystem.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed int s32;

static int s_randomEnabled = -1;
static bool RandomMissionEnabled() {
    if (s_randomEnabled < 0) {
        s_randomEnabled = IniIntL("Multiplayer", "RandomMission", 1) != 0;
        Log("random mission: %s ([Multiplayer] RandomMission, pool=Swatdata.res maps.dat)", s_randomEnabled ? "on" : "off");
    }
    return s_randomEnabled != 0;
}

struct RMText {
    const char* value;
    void Assign(const char* s) { typedef void(__thiscall * Fn)(void*, const char*); ((Fn)(uintptr_t)SWAT_FN_TEXT_SET)(this, s); }
};
struct RMMap {
    const char* name;
    u8 pad04[0x60];
    int playable;
    const char* label;
    const char* preview;
};
struct RMNode { u16 index, parent, left, right; };
struct RMTable {
    void* vtable;
    RMText file;
    u16 root;
    u8 pad0a[6];
    RMNode* nodes;
    u8 pad14[16];
    RMMap** entries;
    int count;
};
struct RMMods {
    bool Registered(const char* name) {
        typedef void*(__thiscall * Fn)(void*, const char*);
        return ((Fn)(uintptr_t)SWAT_FN_RM_MODS_REGISTERED)(this, name) != nullptr;
    }
};
struct RMRoster {
    u8 pad00[0x50];
    RMText mission;
    u8 pad54[0x84 - 0x54];
    int hosting, joined;
};
struct RMOptions {
    u8 pad00[0x10];
    RMText mission;
    void Select(int index) { typedef void(__thiscall * Fn)(void*, int); ((Fn)(uintptr_t)SWAT_FN_RM_OPTIONS_SELECT)(this, index); }
};
struct RMApp {
    u8 pad00[0x4dc];
    RMRoster* roster;
    u8 pad4e0[0x774 - 0x4e0];
    RMOptions* options;
    u8 pad778[0x7e4 - 0x778];
    RMTable* maps;
    u8 pad7e8[16];
    RMMods* mods;
    u32 LoadImageResource(const char* name, int flags) {
        typedef u32(__thiscall * Fn)(void*, const char*, int);
        return ((Fn)(uintptr_t)SWAT_FN_RM_APP_LOAD_IMAGE_RESOURCE)(this, name, flags);
    }
    void ImageName(u32 handle, char* out, int cap) {
        typedef void(__thiscall * Fn)(void*, u32, char*, int);
        ((Fn)(uintptr_t)SWAT_FN_RM_APP_IMAGE_NAME)(this, handle, out, cap);
    }
};
static RMApp* RMAppPtr() { return *(RMApp**)(uintptr_t)SWAT_G_ENGINE; }
static RMTable* RMCreate(int a, const char* name, int c) {
    typedef void*(__cdecl * Fn)(int, const char*, int);
    return (RMTable*)((Fn)(uintptr_t)SWAT_FN_RM_CREATE)(a, name, c);
}
static RMMap* RMFindMap(const char* name, int* index) {
    typedef void*(__cdecl * Fn)(const char*, int*);
    return (RMMap*)((Fn)(uintptr_t)SWAT_FN_RM_FIND_MAP)(name, index);
}

// Only the playable Maps rows in the original SWATDATA/Data/Global/maps.dat.
// Expansion ZIPs, training and user maps never enter the draw.
static const char baseLetters[] = "ABCDFGILMNOPRSXY";
static int BaseId(const char* name) {
    if (!name || strlen(name) != 8) return -1;
    char key[] = "MissionA";
    for (int i = 0; baseLetters[i]; ++i) {
        key[7] = baseLetters[i];
        if (!_stricmp(name, key)) return i;
    }
    return -1;
}

static unsigned s_randomState;
static unsigned Pick(unsigned count) {
    // Keep gameplay's RNG untouched.
    if (!s_randomState) s_randomState = timeGetTime() | 1;
    s_randomState ^= s_randomState << 13;
    s_randomState ^= s_randomState >> 17;
    s_randomState ^= s_randomState << 5;
    return s_randomState % count;
}

// The stock map index and file lookups are case insensitive. A distinctive
// case pattern preserves the hidden selection across the existing 32-byte
// preview, map-change and join fields, even for late joiners.
static char tagged[] = "mIsSiOnA";
static int TaggedId(const char* name) {
    if (!name || strlen(name) != 8 || memcmp(name, "mIsSiOn", 7)) return -1;
    return BaseId(name);
}
static RMMap randomRow;

// Custom's SetMap resolves the ID back to a canonical row, losing its case.
// Keep the real index and scenario setup. Restore the tag only for our row,
// and clear it when stepping onto the same mission by its ordinary name.
static void __thiscall RandomSetMap(void* selfPtr, const char* name) {
    RMOptions* self = (RMOptions*)selfPtr;
    const bool enabled = RandomMissionEnabled();
    const bool ordinary = enabled && TaggedId(self->mission.value) >= 0 && TaggedId(name) < 0;
    int index;
    RMMap* row = RMFindMap(name, &index);
    self->Select(index);
    if (!enabled || !row || !row->name) return;
    if (name == tagged) {
        self->mission.Assign(tagged);
        Log("random mission: selected in Custom map=Mission%c index=%d", tagged[7], index);
    } else if (ordinary && TaggedId(self->mission.value) >= 0) {
        self->mission.Assign(row->name);
    }
}
static RMTable picker;
static RMNode onlyNode;
static RMMap* rows[2049];
static int lastPool = -1;

struct RMCall {
    u8* ebx;
    u8* ebp;
    u32 next;
    const char* argument;   // already pushed for Index or Find
};

static RMTable* PickerTable(RMApp* app, const RMCall* call) {
    RMTable* table = app->maps;
    const u32 pc = call->next;
    // Return addresses after calls to GetMapTable in this exact executable.
    // Only expose the extra slot to the paired count / indexed reads.
    bool lookup = false;
    const char* selected = 0;
    switch (pc) {
    case SWAT_PICKRET_CUSTOM_1: case SWAT_PICKRET_CUSTOM_2: case SWAT_PICKRET_CUSTOM_3: // Custom arrows, title, picture
        if (!app->options) return table;
        selected = app->options->mission.value;
        lookup = TaggedId(selected) >= 0;
        if (!lookup && pc != SWAT_PICKRET_CUSTOM_1) return table;
        break;
    case SWAT_PICKRET_LAN_1: case SWAT_PICKRET_LAN_2: case SWAT_PICKRET_LAN_3: case SWAT_PICKRET_LAN_4: // LAN controls
    case SWAT_PICKRET_CREATE_1: case SWAT_PICKRET_CREATE_2: case SWAT_PICKRET_CREATE_3: case SWAT_PICKRET_CREATE_4: // create / arrows
    case SWAT_PICKRET_LOBBY_1: case SWAT_PICKRET_LOBBY_2: case SWAT_PICKRET_LOBBY_3: case SWAT_PICKRET_LOBBY_4: // lobby selection
    case SWAT_PICKRET_IMAGE_1: case SWAT_PICKRET_IMAGE_2: case SWAT_PICKRET_IMAGE_3: case SWAT_PICKRET_IMAGE_4: // image / label
    case SWAT_PICKRET_PREVIEW_1: case SWAT_PICKRET_PREVIEW_2: case SWAT_PICKRET_PREVIEW_3: case SWAT_PICKRET_PREVIEW_4: // preview / apply
    case SWAT_PICKRET_ARROWS_1: case SWAT_PICKRET_ARROWS_2: case SWAT_PICKRET_ARROWS_3: case SWAT_PICKRET_ARROWS_4: // arrows / receive
    case SWAT_PICKRET_FILL_1: case SWAT_PICKRET_FILL_2: // GameSetupPrompt::Fill
        break;
    case SWAT_PICKRET_INDEX_1: case SWAT_PICKRET_INDEX_2: case SWAT_PICKRET_INDEX_3: // initial / change / preview Index
    case SWAT_PICKRET_SETMISSION_FIND: // SetMission description Find
        lookup = true;
        selected = call->argument;
        if (TaggedId(selected) < 0) return table;
        break;
    default:
        return table;
    }
    if (!table || !table->entries || table->count <= 0) return table;
    const int n = table->count;
    if (n >= (int)(sizeof(rows) / sizeof(rows[0]))) {
        if (lastPool != -2) Log("random mission: picker too large count=%d", n);
        lastPool = -2;
        return table;
    }
    char pool[sizeof(baseLetters)];
    int count = 0;
    unsigned seen = 0;
    for (int i = 0; i < n; ++i) {
        RMMap* map = rows[i] = table->entries[i];
        if (!map || !map->playable) continue;
        int id = BaseId(map->name);
        if (id < 0 || (seen & (1u << id))) continue;
        if (app->mods && app->mods->Registered(map->name)) continue;
        seen |= 1u << id;
        pool[count++] = baseLetters[id];
    }
    if (lastPool != count) {
        Log("random mission: maps=%d eligible=%d randomSlot=%d", n, count, count ? n : -1);
        lastPool = count;
    }
    if (!count) return table;
    pool[count] = 0;

    picker = *table;
    picker.entries = rows;
    picker.count = n + 1;
    rows[n] = &randomRow;
    randomRow.name = tagged;
    randomRow.playable = 1;
    randomRow.label = "Random";
    randomRow.preview = "Create_estab_missionmod";   // stock generic fallback

    if (lookup) {
        const int id = BaseId(selected);
        if (id < 0 || !strchr(pool, baseLetters[id])) return table;
        tagged[7] = baseLetters[id];
        // This specific lookup already has the chosen ID. Point its search
        // tree at the extra row so Index returns the local Random slot.
        onlyNode.index = (u16)n;
        onlyNode.parent = onlyNode.left = onlyNode.right = 0xffff;
        picker.root = 0;
        picker.nodes = &onlyNode;
        if (pc < SWAT_PICKRET_CUSTOM_BASE)
            Log("random mission: hidden selection restored source=%x map=Mission%c", pc, tagged[7]);
    } else {
        // The arrow handlers have normalized their index before the second
        // read. Draw exactly once on entering Random, never on a repaint.
        bool lan = pc == SWAT_PICKRET_CREATE_4 && *(int*)(call->ebx + 0xb0) == n;
        bool lobby = pc == SWAT_PICKRET_ARROWS_2 && *(int*)(call->ebp + 0x98) == n;
        // Debrief Ops (26002) reads the normalized slot here, before
        // broadcasting the map and filling setup. Replay (26003) branches
        // directly to 524531 and never visits this read.
        if (pc == SWAT_PICKRET_PREVIEW_4 && *(int*)(call->ebp + 0x98) == n &&
            app->roster && (app->roster->hosting || !app->roster->joined)) {
            const int previous = BaseId(app->roster->mission.value);
            const char last = previous >= 0 ? baseLetters[previous] : tagged[7];
            char* skip = strchr(pool, last);
            int choices = count;
            if (skip && count > 1) *skip = pool[--choices];
            tagged[7] = pool[Pick((unsigned)choices)];
            Log("random mission: Debrief Ops previous=Mission%c next=Mission%c choices=%d", last, tagged[7], choices);
        } else if (pc == SWAT_PICKRET_CUSTOM_1) {
            // Both Custom directions read the table once, before wrapping.
            // The candidate is committed only if SetMap receives our row.
            tagged[7] = pool[Pick((unsigned)count)];
        } else if (lan || lobby) {
            tagged[7] = pool[Pick((unsigned)count)];
            Log("random mission: selected in %s eligible=%d map=Mission%c", lan ? "LAN create" : "lobby", count, tagged[7]);
        } else if (!strchr(pool, tagged[7])) {
            tagged[7] = pool[0];
            Log("random mission: pool changed, fallback=Mission%c", tagged[7]);
        }
        if ((pc == SWAT_PICKRET_CREATE_2 && *(int*)(call->ebx + 0xb0) == n) ||
            (pc == SWAT_PICKRET_FILL_2 && *(int*)(call->ebp + 0x98) == n))
            Log("random mission: game setup map=Mission%c", tagged[7]);
    }
    return &picker;
}

// Lazy initialization, replicating the original GetMaps body. The two
// vtable calls are done in one asm block because the original relies on
// a stack quirk: slot4 (a plain-ret getter) leaves its `1` argument on
// the stack, and slot1 Load's `ret 8` cleans that plus its own string
// argument. Expressed as two ordinary C++ calls the stack ends up
// imbalanced by 4 and the epilogue returns to garbage (verified crash).
extern "C" RMTable* __fastcall MissionTable(RMApp* app, const RMCall* call) {
    if (!app->maps) {
        app->maps = RMCreate(1, "MapDataTable", 0);
        app->maps->file.Assign("Maps.dat");
        void* table = app->maps;
        void** vtable = *(void***)table;
        asm volatile(
            "pushl $1\n\t"
            "movl %0, %%ecx\n\t"
            "call *0x10(%1)\n\t"    // slot4: returns [table+4] ("Maps.dat"), arg NOT cleaned
            "pushl %%eax\n\t"       // string arg for Load
            "movl %0, %%ecx\n\t"
            "call *0x4(%1)\n\t"     // slot1 Load(string, leftover 1); ret 8 cleans both
            :: "r"(table), "r"(vtable) : "eax", "ecx", "edx", "memory", "cc");
    }
    return PickerTable(app, call);
}

// Capture the caller's picker registers before the compiler can reuse them.
// The original thiscall takes no stack arguments and returns the table in EAX.
// (Call goes through a pointer global: the fastcall symbol is @MissionTable@8,
// awkward to spell in GAS.)
extern "C" void* g_missionTablePtr = (void*)&MissionTable;
extern "C" void RamGetMapsStub();
asm(".text\n"
    ".globl _RamGetMapsStub\n"
    "_RamGetMapsStub:\n"
    "  push %ebp\n"
    "  push %ebx\n"
    "  mov %esp, %edx\n"
    "  call *_g_missionTablePtr\n"
    "  pop %ebx\n"
    "  pop %ebp\n"
    "  ret\n");

// Ops reads its briefing via live # bindings, independently of the picker.
// Use the session's actual mission tag, never the last local arrow selection.
// The host and a joining client may have browsed different maps.
struct RMField {
    u32 vtable;
    void* destination;
    RMText expression;
};
static void RMResolve(RMText* expr, void* dest) {
    typedef void(__cdecl * Fn)(void*, void*);
    ((Fn)(uintptr_t)SWAT_FN_RM_RESOLVE)(expr, dest);
}

static int BriefingField(const char* key) {
    if (!key) return -1;
    if (!_stricmp(key, "gameinfo.missionname")) return 0;
    if (!_stricmp(key, "gameinfo.missiondesc")) return 1;
    if (!_stricmp(key, "gameinfo.objectives")) return 2;
    if (!_stricmp(key, "opsprompt.entry")) return 3;
    if (!_stricmp(key, "opsprompt.entry2")) return 4;
    if (!_stricmp(key, "gameinfo.missionestab")) return 5;
    return -1;
}

// HudForwarder53f710::Call. Only replace known text and sprite bindings.
// All other binding types, including buttons and lists, use the stock resolver.
static void __thiscall RandomFieldApply(void* selfPtr) {
    RMField* self = (RMField*)selfPtr;
    const bool image = self->vtable == SWAT_VT_RM_FIELD_IMAGE;
    if (self->destination && (image || self->vtable == SWAT_VT_RM_FIELD_TEXT)) {
        int field = BriefingField(self->expression.value);
        if (field >= 0 && image == (field == 5)) {
            RMApp* app = RMAppPtr();
            int id = RandomMissionEnabled() && app && app->roster ?
                TaggedId(app->roster->mission.value) : -1;
            static int previous = -2;
            static unsigned reported;
            if (previous != id) {
                previous = id;
                reported = 0;
                Log("random mission: briefing hidden=%d", id >= 0 ? 1 : 0);
            }
            if (id >= 0) {
                if (!(reported & (1u << field))) {
                    reported |= 1u << field;
                    Log("random mission: masked %s map=Mission%c", self->expression.value, baseLetters[id]);
                }
                if (image) {
                    // Use the native 244x179 Ops placeholder, not the small
                    // 127x95 create-game thumbnail. Keep the existing handle
                    // across refreshes and reload only if the resource changed.
                    u32* sprite = (u32*)self->destination;
                    char current[128] = {0};
                    if (*sprite) app->ImageName(*sprite, current, 127);
                    if (_stricmp(current, "Estab_MissionMod") &&
                        _stricmp(current, "Estab_MissionMod.bmp")) {
                        *sprite = app->LoadImageResource("Estab_MissionMod", 1);
                        static int loads;
                        if (loads < 8) {
                            ++loads;
                            Log("random mission: Ops placeholder handle=%x load=%d", *sprite, loads);
                        }
                    }
                } else {
                    RMText* text = (RMText*)self->destination;
                    const char* replacement = field == 0 ? "Random" :
                        field >= 3 ? "Hidden" : "Mission details hidden until deployment.";
                    if (!text->value || strcmp(text->value, replacement)) text->Assign(replacement);
                }
                return;
            }
        }
    }
    RMResolve(&self->expression, self->destination);
}

void EnhancedInstallRandomMission() {
    if (!RandomMissionEnabled()) { Log("random mission: hooks skipped (RandomMission=0)"); return; }
    static const uint8_t expectSetMap[5] = {0x56, 0x8b, 0xf1, 0x8b, 0x4c};     // @0x452a20
    static const uint8_t expectGetMaps[5] = {0x56, 0x8b, 0xf1, 0x8b, 0x86};    // @0x407890
    static const uint8_t expectApply[5] = {0x8b, 0x41, 0x04, 0x83, 0xc1};      // @0x53f710
    int ok = 0;
    ok += EnhancedHookEntry(SWAT_FN_RM_OPTIONS_SET_MAP, expectSetMap, (void*)&RandomSetMap) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_RM_APP_GET_MAPS, expectGetMaps, (void*)&RamGetMapsStub) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_RM_FIELD_APPLY, expectApply, (void*)&RandomFieldApply) ? 1 : 0;
    Log("random mission: %d/3 hooks installed", ok);
}
