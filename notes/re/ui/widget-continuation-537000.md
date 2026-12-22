# Widget continuation: `0x537000–0x547000`

This pass resolves callback, layout, prompt, and cleanup paths around the widget constructors. Ghidra's no-analysis range export found 165 function bodies in the interval. The merged `0x53c800` body remains a marker; it is not treated as a normal function.

## Callback and layout paths

| Address | Conservative name | Evidence |
|---|---|---|
| `0x537240` | `HANDLE_WIDGET_EDITOR_CONFIG_TAGS` | Parses `controls`, `console`, and `xedit` tags, then dispatches through virtual slots at `+0x84`, `+0x78`, and `+0x7c`. Also handles edit-mode exit and last-prompt state. Has many vtable data references and direct callers. |
| `0x5377e0` / `0x537840` | register/unregister prompt music source | Add/reuse or unlink 0x0c-byte list nodes keyed by prompt id; both refresh prompt music. |
| `0x5378a0` | `UPDATE_UI_PROMPT_MUSIC` | Selects the current registered prompt music source and starts it through the audio manager. |
| `0x538500` | `PARSE_WIDGET_BUTTON_STYLE_CONFIG` | Parses widget properties, geometry, colors, values, `arrow`, rollover/chirp sounds, and selection state. |
| `0x53b9d0` | `CREATE_LOBBY_WIDGET_FROM_TAG` | Maps lobby-specific tags to child-control classes; see tag table below. |
| `0x53c270` | `SCROLL_CONTAINER_VISIBLE_CHILD_WINDOW` | Updates first-visible index at `+0x108`; repeats in 100 ms steps, clamps against item count and visible rows, then relayouts. |
| `0x53c340` | `LAYOUT_CONTAINER_CHILDREN_AND_SCROLLBARS` | Uses child array/count at `+0xc0/+0xc4`, visible start/count at `+0x108/+0x10c`, and viewport geometry at `+0x60..+0x6c`. Positions visible children and creates, moves, or hides scroll buttons. |

The lobby factory tag/id table at `0x6ad8f0` is:

| Id | Tag |
|---:|---|
| 1 | `test` |
| 2 | `langamelist` |
| 3 | `status` |
| 4 | `lanclientlist` |
| 5 | `wonroomclientlist` |
| 6 | `wongameclientlist` |
| 7 | `wongamelist` |
| 8 | `wonchatroomlist` |
| 9 | `gamechatlog` |
| 10 | `roomchatlog` |
| 11 | `chatentry` |
| 12 | `careerlist` |
| 13 | `savegamelist` |

## Cleanup and base chains

The deleting wrappers call the paired destructor and conditionally free the object. Vptrs and base-call sequences support these identifications:

| Wrapper → destructor | Cleanup evidence |
|---|---|
| `0x537af0 → 0x537a90` | vptr `0x663ae4`; releases manager/member allocation. |
| `0x537b10 → 0x537b30`; `0x537b80 → 0x537ba0` | vptrs `0x663af4` / `0x663aec`; release members and reset subobject vptr to `0x663afc`. |
| `0x537c70 → 0x537c90`; `0x53c6f0 → 0x53c710` | Button-derived vptr `0x663b9c`; clear active-button global, release members, chain to shared widget destructor `0x534c10`. |
| `0x538d90 → 0x538db0` | Text vptr `0x663ce0`; release text members, then `0x534c10`. |
| `0x539940 → 0x539960` | Edit-text vptr `0x663d90`; release edit state, then text and shared widget bases. |
| `0x53aa90 → 0x53aab0`; `0x53c0f0 → 0x53c110` | Textbutton vptr `0x663e38`; tears down text and button bases. The second body has the same vptr and similar teardown but remains a separate address pending byte-level equivalence proof. |
| `0x53b360 → 0x53b380` | Container vptr `0x663edc`; releases member at `[this+0x2f]`, then `0x534c10`. |
| `0x53bf10 → 0x53bf30`; `0x53f730 → 0x53f6b0` | Pulldown and manager vptrs `0x663f7c` / `0x66401c`; release manager/member state and chain to shared widget cleanup where applicable. |
| `0x53ee70 → 0x53ee90` | Togglebutton vptr `0x664174`; cleans toggle members, button base, and shared widget base. |
| `0x53f750 → 0x53f770`; `0x53f7c0 → 0x53f7e0` | vptrs `0x663d88` / `0x66416c`; release state and reset subobject vptr to `0x663afc`. |
| `0x53f8a0 → 0x53f8c0`; `0x5401d0 → 0x5401f0`; `0x543940 → 0x543960` | vptrs `0x664218`, `0x6642d0`, `0x664420`; install own vptr and call base destructor `0x536440`. |
| `0x541550 → 0x541540` | Trivial destructor installs vptr `0x664418`; the only direct caller is its deleting wrapper. |
| `0x544200 → 0x544220` | vptr `0x6644d8`; releases three members and calls `0x536440`. |
| `0x545e10 → 0x545e30` | Join-prompt vptr `0x664570`; calls base cleanup `0x54d980`. |

These vptr-specific labels are intentionally conservative where class identities are not established. The confirmed constructor anchors and earlier factory evidence are in [ui-widget-constructor-family.md](ui-widget-constructor-family.md).

## Other resolved work in the interval

Several functions in this address range are prompt/network or game-info code rather than widget methods:

- `0x53fa40` builds game-info prompt lines for game type, difficulty, language, mission/CRC, download errors, and players.
- `0x543000` checks network-player timers, reports timeout/drop UI messages, removes expired clients, and refreshes network UI.
- `0x545e40` starts a join prompt: formats the target address, attempts peer connection, and changes the prompt among `CouldntConnect`, `SendingJoin`, and `Waiting` states.
- `0x5403b0` reads `swat.ini` startup/profile settings into object fields. Its owner/caller is outside this range, so it remains generically named.

## Remaining uncertainty

- `0x53aab0` and `0x53c110` have the same vptr and similar base teardown, but should only be merged after comparing their bytes and construction callers.
- The class identities of the miscellaneous `0x536440`-derived vptrs remain open; names retain their vptr/address anchors.
- `0x5403b0` needs caller context from its owner outside this interval.
- `0x53c800` remains a merged-body marker, as requested.
