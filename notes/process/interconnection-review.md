# Interconnection review of swat_qol (2026-12-20)

Goal (backlog item D): where can our code lean on SWAT code instead of
reimplementing it? Reviewed our source sizes and engine references.
No code changes - this is a note; the "decomp needed" column says what
must be understood first.

| Area | Current state | Interconnection opportunity | Decomp needed? |
|---|---|---|---|
| rag.cpp (1,274 lines) | ZERO SWAT_FN references - fully standalone physics | Drive from real skeleton: read bone world matrices (bone+0x18 written by SKELETON_FK in SKIN_UPDATE, driver ACTIVE_ENTRY_GET), simulate, write back | Mostly no - seam mapped (notes/re/runtime/skeleton-bones.md). Still unknown: where skin vertex buffers live (SKIN_UPDATE interior), collision shapes source |
| TeamYield (qol.cpp) | Direct position writes at Char+0x1c/0x24 | Use officer action state (+0x14), group mode (+0xB1C), officer entries; post real orders via builder family | Yes - builder interiors (0x4E13xx-0x4E30xx: what order each posts via BIG_4E3A10 -> SET_OFFICER_ACTION_STATE) |
| cells.cpp (724 lines) | Own .scn parser + own BSP walk (CurrentCell); engine FS used for loading | Runtime walk could call engine BSP_LOOKUP (0x57F5D0) and read solid+0x110 cell table | No - structure already mapped; only implementation |
| movieproxy.cpp + inflate.h (renderer) | Own inflate implementation | Engine has zlib: INFLATE_CORE_59CEF0, CRC32_59B530, INFLATE_STATE_59B100 | Risky - need to verify engine zlib is initialized when movies play; probably keep ours |
| ctxmenu.cpp (466 lines) | Own SWAT4-style menu | Native CONTROL_MENU_* exists | No - ours is intentional UX |
| gamefix.cpp (1,349) | Patches of engine constants/sites | Already maximally interconnected (patches, not reimplementation) | n/a |

Priority: rag.cpp is the biggest win (fully decoupled today, seam now
known); TeamYield second (needs builder interiors decompiled).
