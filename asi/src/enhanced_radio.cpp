// Enhanced radio queue/limit, ported (Enhanced radio_dialog.cpp): the
// M68 dialogue scheduler waits for each officer report + TOC reply to
// finish before dispatching the next (QueueReports), and ignores repeat
// compliance calls from a speaker already waiting/playing
// (LimitCompliance). Original conversation array, clock and speaker
// routing kept; logic/structs from the Enhanced decompile — see
// notes/re/catalog/enhanced-decomp-findings.md "Radio dialogues / M68".
#include "enhanced.h"
#include <stddef.h>
#include <string.h>

typedef unsigned char u8;
typedef signed int s32;
typedef float f32;
typedef double f64;

struct M68DialogLine {
    const char* m_speaker;
};
static f32 DialogLineGetDuration(M68DialogLine* l) {
    typedef float(__thiscall * Fn)(void*);
    return ((Fn)(uintptr_t)SWAT_FN_M68_DIALOG_LINE_GET_DURATION)(l);
}
struct M68ConvLineArray {
    void* vtable;
    M68DialogLine** m_items;
    s32 m_count;
};
struct M68ConvEntry {
    s32 loaded;
    const char* key;   // noun.verb.case
    M68ConvLineArray m_lines;
};
struct M68VoiceQueue {
    struct Items { void* vt; struct M68VoiceItem** items; int m_count; } m_queue;
    u8 pad[0x60 - 12];
};
struct M68VoiceItem { M68DialogLine* line; };
static_assert(sizeof(M68VoiceQueue) == 0x60, "voice queue size");
static void VoiceQueueUpdate(M68VoiceQueue* q) { typedef void(__thiscall * Fn)(void*); ((Fn)(uintptr_t)SWAT_FN_M68_VOICE_QUEUE_UPDATE)(q); }
static f32 VoiceQueueLine(M68VoiceQueue* q, M68DialogLine* line, u8 priority) {
    typedef float(__thiscall * Fn)(void*, void*, int);
    return ((Fn)(uintptr_t)SWAT_FN_M68_VOICE_QUEUE_QUEUE_LINE)(q, line, priority);
}
static bool VoiceQueueContains(M68VoiceQueue* q, M68DialogLine* line) {
    for (int i = 0; i < q->m_queue.m_count; ++i)
        if (q->m_queue.items[i]->line == line) return true;
    return false;
}
struct M68DialogActorVoice {
    M68VoiceQueue* GetVoiceQueue() const {
        typedef void*(__thiscall * Fn)(const void*);
        return (M68VoiceQueue*)((Fn)(uintptr_t)SWAT_FN_M68_DIALOG_ACTOR_VOICE_GET_VOICE_QUEUE)(this);
    }
};
struct M68DialogActor {
    u8 pad[0x484];
    M68DialogActorVoice m_voiceHost;
};
static M68ConvEntry* M68GetConv(s32 id) {
    typedef void*(__cdecl * Fn)(int);
    return (M68ConvEntry*)((Fn)(uintptr_t)SWAT_FN_M68_GET_CONV)(id);
}
static M68DialogActor* M68FindActorById(s32 id) {
    typedef void*(__cdecl * Fn)(int);
    return (M68DialogActor*)((Fn)(uintptr_t)SWAT_FN_M68_FIND_ACTOR_BY_ID)(id);
}
static float& GameTime() { return *(float*)(uintptr_t)SWAT_G_M71_GAME_TIME; }

struct M68ConvState {
    s32 m_convId;
    s32 m_lineIdx;
    f32 m_startTime;
    f32 m_endTime;
    s32 m_defaultSpeaker;
    s32 m_speakerId;
    u8 m_priority;
    u8 m_pad[3];
    M68DialogLine* GetCurLine() {
        M68ConvLineArray* arr = &M68GetConv(m_convId)->m_lines;
        return arr->m_items[m_lineIdx];
    }
    f32 GetExpectedEnd() { return DialogLineGetDuration(GetCurLine()) + m_startTime; }
    void UpdateSpeaker() { typedef void(__thiscall * Fn)(void*); ((Fn)(uintptr_t)SWAT_FN_M68_CONV_STATE_UPDATE_SPEAKER)(this); }
    static void* operator new(size_t) {
        typedef void*(__cdecl * Fn)(uint32_t);
        return ((Fn)(uintptr_t)SWAT_FN_M68_ALLOC)(sizeof(M68ConvState));
    }
    static void operator delete(void* p) {
        typedef void(__cdecl * Fn)(void*);
        ((Fn)(uintptr_t)SWAT_FN_M68_FREE)(p);
    }
};
static_assert(sizeof(M68ConvState) == 0x1C, "conv state size");

struct M68ConvPtrArrayOps {
    void* m_vftable;
    M68ConvState** m_items;
    s32 m_count;
    s32 m_capacity;
    s32 m_growBy;
    s32 m_ownsItems;
    void Add(M68ConvState* item) { typedef void(__thiscall * Fn)(void*, void*); ((Fn)(uintptr_t)SWAT_FN_M68_CONV_PTR_ARRAY_OPS_ADD)(this, item); }
    void Remove(M68ConvState* item) { typedef void(__thiscall * Fn)(void*, void*); ((Fn)(uintptr_t)SWAT_FN_M68_CONV_PTR_ARRAY_OPS_REMOVE)(this, item); }
};

struct M68DialogPlayerOps {
    u8 pad[0x0C];
    M68ConvPtrArrayOps m_convs;
    M68VoiceQueue m_ltQueue, m_hgQueue;

    void DelaySpeakerConvs(s32 speakerId, f32 newStart, s32 skipIdx) {
        for (s32 j = 0; j < m_convs.m_count; ++j) {
            if (j != skipIdx) {
                M68ConvState* other = m_convs.m_items[j];
                if (other->m_speakerId == speakerId) {
                    if (other->m_endTime > GameTime() || other->m_endTime == 0.0f) {
                        other->m_startTime = newStart;
                        if (other->m_endTime != 0.0f) other->m_endTime = other->GetExpectedEnd();
                    }
                }
            }
        }
    }
};
static_assert(offsetof(M68DialogPlayerOps, m_hgQueue) == 0x84, "hg queue offset");

static int s_limitCompliance = -1, s_queueReports;
static void RadioSettings() {
    if (s_limitCompliance != -1) return;
    s_limitCompliance = IniIntL("Gameplay.Radio", "LimitCompliance", 1) != 0;
    s_queueReports = IniIntL("Gameplay.Radio", "QueueReports", 1) != 0;
    Log("radio: LimitCompliance=%d QueueReports=%d ([Gameplay.Radio])", s_limitCompliance, s_queueReports);
}

// Match a complete token. Only the five outgoing HUD verb families qualify.
// COMPLY_1..3 and NO_COMPLY are responses and must remain independent.
static bool Token(const char* text, const char* name, bool numbered) {
    if (!text) return false;
    while (*name) {
        char c = *text++;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c != *name++) return false;
    }
    if (numbered) {
        if (*text < '0' || *text > '9') return false;
        ++text;
    }
    return !*text || *text == '.' || *text == '!';   // 'ELEMENT!' is the team channel with an urgency suffix
}
static bool Compliance(M68ConvEntry* entry) {
    const char* p = entry->key;
    if (!p) return false;
    while (*p && *p != '.') ++p;
    if (!*p) return false;
    ++p;
    return Token(p, "DEFAULT_COMPLY", true) || Token(p, "SUS_COMPLY_", true) ||
           Token(p, "CIVI_COMPLY_", true) || Token(p, "HOST_COMPLY_", true) ||
           Token(p, "HOST_C_COMPLY", false);
}
// Command-net conversations: officer calls to TOC and TOC/HQ replies. Runtime data
// (2026-12-22) shows them as 1-2 line convs spoken by ELEMENT (team channel, logged
// 'ELEMENT!') / HIGHGRND / LT - the old "line 2 = LT" report shape never occurred.
static bool Report(M68ConvEntry* entry) {
    if (!entry) return false;
    M68ConvLineArray& lines = entry->m_lines;
    for (int i = 0; i < lines.m_count && i < 2; ++i) {
        const char* sp = lines.m_items[i]->m_speaker;
        if (Token(sp, "ELEMENT", false) || Token(sp, "HIGHGRND", false) || Token(sp, "LT", false)) return true;
    }
    return false;
}

static void __thiscall RadioUpdate(void* selfPtr, f32) {
    M68DialogPlayerOps* self = (M68DialogPlayerOps*)selfPtr;
    RadioSettings();
    bool reportBusy = false;
    VoiceQueueUpdate(&self->m_ltQueue);
    VoiceQueueUpdate(&self->m_hgQueue);
    for (s32 i = 0; i < self->m_convs.m_count; ++i) {
        M68ConvState* cs = self->m_convs.m_items[i];
        if (cs->m_endTime <= GameTime() && cs->m_endTime != 0.0f) {
            M68ConvEntry* conversation = M68GetConv(cs->m_convId);
            M68ConvLineArray* lines = &conversation->m_lines;
            if (lines->m_count > cs->m_lineIdx + 1) {
                M68ConvState* cur = self->m_convs.m_items[i];
                cur->m_startTime = GameTime();
                cur->m_endTime = 0.0f;
                cur->m_lineIdx++;
            } else {
                M68ConvState* cur = self->m_convs.m_items[i];
                if (s_queueReports && Report(conversation))
                    Log("radio: report finished id=%d caller=%d", cur->m_convId, cur->m_defaultSpeaker);
                if (s_limitCompliance && Compliance(conversation))
                    Log("radio: compliance finished id=%d speaker=%d", cur->m_convId, cur->m_defaultSpeaker);
                self->m_convs.Remove(cur);
                delete cur;
                reportBusy = false;   // the native loop rescans from the front
                i = -1;
                continue;
            }
        }
        self->m_convs.m_items[i]->UpdateSpeaker();
        M68VoiceQueue* vq;
        s32 spkId = self->m_convs.m_items[i]->m_speakerId;
        if (spkId == 1001) {
            vq = &self->m_ltQueue;
        } else if (spkId == 1002) {
            vq = &self->m_hgQueue;
        } else {
            M68DialogActor* act = M68FindActorById(spkId);
            if (!act) continue;
            vq = act->m_voiceHost.GetVoiceQueue();
        }
        if (!vq) continue;
        bool report = s_queueReports && Report(M68GetConv(cs->m_convId));
        if (report) {
            if (reportBusy) continue;
            reportBusy = true;
            if (cs->m_endTime != 0.0f || self->m_ltQueue.m_queue.m_count || vq->m_queue.m_count)
                continue;
            {   // Never overlap two command-net conversations: different speakers use different
                // voice queues, so the per-queue checks above miss cross-speaker overlap.
                bool otherActive = false;
                for (s32 j = 0; j < self->m_convs.m_count; ++j) {
                    if (j == i) continue;
                    M68ConvState* o = self->m_convs.m_items[j];
                    if (o->m_endTime > GameTime() && Report(M68GetConv(o->m_convId))) { otherActive = true; break; }
                }
                if (otherActive) continue;
            }
            if (cs->m_lineIdx == 1) {
                M68DialogActor* caller = M68FindActorById(cs->m_defaultSpeaker);
                M68VoiceQueue* voice = caller ? caller->m_voiceHost.GetVoiceQueue() : 0;
                if (voice && VoiceQueueContains(voice, M68GetConv(cs->m_convId)->m_lines.m_items[0]))
                    continue;
            }
        }
        if (vq->m_queue.m_count != 0 && !self->m_convs.m_items[i]->m_priority) continue;
        M68ConvState* cur = self->m_convs.m_items[i];
        if (cur->m_endTime == 0.0f && cur->m_startTime <= GameTime()) {
            u8 prio = cur->m_priority;
            M68DialogLine* line = cur->GetCurLine();
            M68ConvState* cur2 = self->m_convs.m_items[i];
            f32 end = VoiceQueueLine(vq, line, prio);
            if (report)
                Log("radio: dispatched report=%d line=%d speaker=%d caller=%d", cs->m_convId, cs->m_lineIdx + 1, spkId, cs->m_defaultSpeaker);
            else if (s_limitCompliance && Compliance(M68GetConv(cs->m_convId)))
                Log("radio: dispatched compliance id=%d speaker=%d", cs->m_convId, spkId);
            cur2->m_startTime = GameTime();
            cur2->m_endTime = end;
            M68ConvState* cur3 = self->m_convs.m_items[i];
            s32 speaker = cur3->m_speakerId;
            f32 time = cur3->m_endTime;
            self->DelaySpeakerConvs(speaker, time, i);
        }
    }
}

static f32 __thiscall RadioAddConversation(void* selfPtr, s32 convId, u8 priority, s32 speakerId) {
    M68DialogPlayerOps* self = (M68DialogPlayerOps*)selfPtr;
    RadioSettings();
    M68ConvEntry* entry = (s_limitCompliance || s_queueReports) ? M68GetConv(convId) : 0;

    if (s_limitCompliance && Compliance(entry)) {
        for (int i = 0; i < self->m_convs.m_count; ++i) {
            M68ConvState* previous = self->m_convs.m_items[i];
            if (previous->m_defaultSpeaker != speakerId ||
                !Compliance(M68GetConv(previous->m_convId))) continue;
            Log("radio: suppressed compliance speaker=%d id=%d active=%d", speakerId, convId, previous->m_convId);
            return previous->m_endTime ? previous->m_endTime : previous->GetExpectedEnd();
        }
        Log("radio: queued compliance speaker=%d id=%d", speakerId, convId);
    }
    bool report = s_queueReports && Report(entry);
    if (report) {
        int ahead = 0;
        for (int n = 0; n < self->m_convs.m_count; ++n)
            if (Report(M68GetConv(self->m_convs.m_items[n]->m_convId))) ++ahead;
        Log("radio: queued report=%d speaker=%d reportsAhead=%d", convId, speakerId, ahead);
    }
    f32 startTime = GameTime();
    if (priority && !report) {
        f32 pushTime = GameTime() + 1.0f;
        self->DelaySpeakerConvs(speakerId, pushTime, -1);
    } else {
        f32 maxEnd = GameTime();
        for (s32 j = 0; j < self->m_convs.m_count; ++j) {
            M68ConvState* cs = self->m_convs.m_items[j];
            if (cs->m_speakerId == speakerId) {
                f32 end = cs->GetExpectedEnd();
                if (end > maxEnd) maxEnd = end;
            }
        }
        startTime = maxEnd;
    }
    M68ConvState* item = new M68ConvState();
    item->m_convId = convId; item->m_speakerId = speakerId; item->m_defaultSpeaker = speakerId;
    item->m_startTime = startTime; item->m_priority = priority;
    item->m_lineIdx = 0; item->m_endTime = 0.0f;
    self->m_convs.Add(item);
    M68ConvState* last = self->m_convs.m_items[self->m_convs.m_count - 1];
    return DialogLineGetDuration(last->GetCurLine()) + last->m_startTime;
}

void EnhancedInstallRadio() {
    RadioSettings();
    if (!s_queueReports && !s_limitCompliance) { Log("radio: hooks skipped (both settings off)"); return; }
    static const uint8_t expectUpdate[5] = {0x83, 0xec, 0x10, 0x55, 0x56};       // @0x6035c0
    static const uint8_t expectAdd[5] = {0x83, 0xec, 0x08, 0xa1, 0x4c};          // @0x6037f0
    int ok = 0;
    ok += EnhancedHookEntry(SWAT_FN_DIALOG_PLAYER_OPS_UPDATE, expectUpdate, (void*)&RadioUpdate) ? 1 : 0;
    ok += EnhancedHookEntry(SWAT_FN_DIALOG_PLAYER_OPS_ADD_CONVERSATION, expectAdd, (void*)&RadioAddConversation) ? 1 : 0;
    Log("radio: %d/2 hooks installed", ok);
}
