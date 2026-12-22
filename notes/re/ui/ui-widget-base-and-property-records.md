# UI widget base and property records: `0x527000–0x537000`

## Keep the two array shapes separate

The phrase “0x0c-stride array” refers to the global table used by `_RMResolve` (`0x5280a0`), not to the helper family at `0x5342f0–0x5343f0`.

### Global `_RMResolve` key table

The table begins at `0x006aa1fc`; a row is 12 bytes:

| Offset | Observed value |
|---:|---|
| `+0x00` | numeric command/property ID |
| `+0x04` | 0/1 flag; the resolver reads this as a byte at `0x006aa200 + row*0x0c` |
| `+0x08` | pointer to the property key string |

The resolver scans rows in this layout, compares a requested key, then dispatches on the numeric ID and flag. The first 256 rows inspected had no terminator, so the full row count remains open. Sample keys establish the table’s scope: `ed_ctrl_name_in/out`, `ed_sprite_in/out`, `ed_color_in/out`, `ed_frames_in/out`, `ed_txt_*`, `gameprefs.*`, `gameinfo.*`, and `optionsprompt_*`. These keys connect the global table to UI and game-setup property resolution; they do not identify the table as a widget vtable.

`0x5280a0` already has the `_RMResolve` symbol, so it remains unchanged. Its code uses the record helpers below, and its incoming call is at `0x424abe`; that caller’s larger owner/context remains to be read.

### Thirteen property records, each `0x24` bytes

The `0x5342f0–0x5343f0` accessors are called from `_RMResolve`. `0x5342f0` clamps indices outside 0–12 to zero and returns `this + index*0x24`. The other getters read fields from those records:

| Record offset | Accessor | Behavior |
|---:|---:|---|
| `+0x00` | `0x5343f0` | null/empty string check |
| `+0x04` | `0x534310` | dword getter |
| `+0x08` | `0x534330` | dword getter |
| `+0x0c` | `0x534350` | dword getter |
| `+0x10` | `0x534370` | dword getter |
| `+0x14` | `0x534390` | dword getter |
| `+0x1c` | `0x5343b0` | dword getter |
| `+0x20` | `0x5343d0` | byte getter |

The holes at `+0x18` and between the final byte and stride boundary are not assigned semantic meanings in this pass. `0x534430` is another structure: it reads a pointer from a dynamic array at object `+0x2c`, using the count at `+0x30`. `0x534450` reads one of ten dword slots and returns `0xfffffffe` on an invalid index. `0x534610` initializes a 16-dword property-default record with empty-string sentinels and numeric defaults; `_RMResolve` calls it at `0x5295fd`.

This corrects the old `ARRAY_C_*` registry comments: those helpers do **not** use a `0x0c` stride. They index 13 records at `0x24` bytes each. The `0x0c` stride belongs to the separate global key table above.

## Widget base and vtable behavior

The already named base constructor/destructor at `0x534ae0` and `0x534c10` anchor the shared widget object. The constructor installs primary vptr `0x663a44` and a manager/member vptr at `+0x90` (`0x663ae4`), initializes default coordinates/rectangles, enabled state, interaction flags, and a default color. The destructor resets the related vptrs, clears the active/hover/selected widget globals when they point to the object, releases optional resource/list state, and tears down the two manager/member allocations. Factory and derived constructor callers confirm the base constructor; 28 cleanup paths call the base destructor.

Several generic “constructor” labels in this range were actually destructors:

| Address | Evidence |
|---:|---|
| `0x527010` / `0x527030` | deleting wrapper and destructor pair; `0x527030` installs vptr `0x6639a0`, releases owned members and calls `0x537c90` |
| `0x5270c0` / `0x5270e0` | deleting wrapper and destructor pair; `0x5270e0` installs vptr `0x663900` and chains to base destructor `0x534c10` |

The `0x537c90` cleanup target is beyond this range; its role is not inferred here.

The shared interaction methods all consult virtual hit-test slot `+0x80` and update the byte flags at object `+0x40`. `0x534e10` records pointer offset and claims the capture global; `0x534e80` snapshots the initial rectangle and sets drag state; `0x534f00` sets a held-state bit. The matching release helpers at `0x535010`, `0x535070`, and `0x5350b0` clear those bits and update the active-widget global as appropriate. Their references from multiple widget vtables show they are shared base behavior, not class-specific methods.

`0x5350f0` handles editor key commands that move/resize a widget and open its `.props.con` file. `0x535710` draws a widget’s bitmap or fill and, for the selected widget, an animated border. `0x535a90` checks the selection rectangle; `0x535ae0` changes the widget rectangle from pointer movement while preserving nonzero width and height. `0x535cc0` parses widget property text into geometry, flags, color, and resource-related fields; its callers include progress, text, textbutton, container, and togglebutton setup paths.

## Boundaries and follow-up

Ghidra identifies a large merged body at `0x527140`; it remains a merged marker rather than a source of method names. Continue the widget family at `0x537000–0x547000`, including the `0x537c90` cleanup target and the global-list helpers. Read the owner/caller of `_RMResolve` around `0x424abe` if the property table’s dispatch semantics need to be named more precisely.

The supported renames and corrected field comments are in `tools/batch3c13-names.json` and `shared/swat_symbols.h`.
