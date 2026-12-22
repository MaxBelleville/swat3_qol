# Class and method family: `0x517000–0x527000`

## Method

Ghidra 12.2 headless output for this window identified 166 function bodies. I grouped the clear constructor/destructor cases by final vptr, allocation size, and calls to base/member cleanup. This is not a class-name recovery: vptr labels are used where the binary evidence establishes layout but no RTTI or class string identifies the type. Large methods were read with their incoming/outgoing references; addresses with incomplete caller context remain generic.

## Constructor and destructor evidence

| Final vptr / layout | Construction evidence | Destruction evidence | Confidence |
|---|---|---|---|
| `0x663130`, 0x1c bytes | `0x5171b0` allocates 0x1c, begins with base vptr `0x663120`, calls `0x473190`, then installs `0x663130` | `0x5172b0` installs `0x663130`, calls `0x473250`, then restores `0x663120`; deleting wrapper `0x517290` calls it and conditionally frees | High; wrapper omitted from current symbol batch because absent from the registry |
| `0x663140`, 0x78 bytes | `0x517550` begins at base `0x663120`, calls `0x477370` and `0x473660`, installs `0x663140` | `0x517680` destroys the embedded/base state at `+0xe`, calls `0x4773c0`, restores base; `0x517660` is deleting wrapper | High; deletion wrapper omitted because absent from registry |
| `0x663154`, 0x48 bytes | `0x517b80` calls `0x472ec0` and `0x472a70`, ending at `0x663154` | `0x517cb0` destroys embedded `0x65d56c` at `+0x30`, calls `0x472f10`, restores `0x663120`; `0x517c90` is deleting wrapper | High; deletion wrapper omitted because absent from registry |
| `0x663164`, 0x11c bytes | `0x517ec0` builds on `0x663154`, repeats embedded element initialization, then installs `0x663164` | `0x518000` tears down repeated `0x65d56c` members, chains through `0x472f10`, and restores base | High |
| `0x663174`, 0x19c bytes | `0x518890` calls `0x517ec0` then initializes additional members and installs `0x663174` | `0x518970` releases repeated embedded members and chains to base cleanup | High |
| `0x66318c`, 0x128 bytes | `0x518fc0` starts from `0x663120`, initializes several embedded objects and ends at `0x66318c` | `0x5190d0` frees/releases two embedded `0x65d56c` members and calls matching member cleanup | High, but not renamed in this batch |
| `0x6631ac`, 0x44 bytes | `0x51a090` starts from `0x663120`, calls `0x477370`, installs `0x6631ac` | `0x51a190` calls `0x4773c0` and restores base | High, existing generic entry mislabeled ctor in the registry |
| `0x6631c8`, 0x98 bytes | `0x51a3c0` initializes data via `0x56b930`, installs an embedded `0x6631d8` vptr, clears state fields and installs `0x6631c8` | `0x51a500` releases two element arrays and nested heap state, then restores base | High pairing; data-driven role unresolved |

This pass corrected destructor labels for registry entries that were generically recorded as constructors (`0x517680`, `0x517cb0`, `0x518000`, `0x518970`). `0x517ec0` and `0x518890` remain constructors. Additional vptr families later in the range have destructor evidence (`0x66363c` at `0x522550`, `0x6636f4` at `0x522a00`, `0x663844` at `0x525970`); their constructor sites need a separate incoming-vptr pass.

## Larger method groups

### Flash color envelope: `0x518080` → `0x518ec0`, `0x518350`

`0x518080` reads the config keys `flashcolor`, `flashrange`, `holdcolor`, `holdrange`, `attack`, `decay`, `sustain`, `release`, `color`, and `range`, applying defaults when keys are absent. It calls `0x518ec0` to store/reset the base range value. The function is referenced by vtable data at `0x663168` and called during initialization at `0x518b60`.

`0x518350` advances a four-state phase byte at `+0x100` and elapsed time at `+0x114`. It ramps the flash color/intensity through attack, hold transition, sustain, and release using fields loaded by `0x518080`, then updates the base color/range through `0x472f70` and `0x473120`. Its vtable data is at `0x66316c`; caller `0x518e8f` supplies the per-step delta. These string and call relationships justify behavior-level names while leaving the containing class unnamed.

### Randomized effect point and projected trail: `0x51aab0` → `0x51ace0`

`0x51ace0` has one direct caller (`0x51aa1c`) and calls `0x51aab0` to request/reseed a point record. The callee chooses a random angle and radius around a center reached through `DAT_006c0ddc` and `+0xc114`, then uses virtual ray/visibility checks to fill the record. The parent interpolates the point between two stored times, creates a short vertical segment, projects its samples through engine methods (`0x564510`, `0x579d00` and a renderer vcall), and emits the trail when the point lifetime ends. The names describe these observed operations; exact visual effect identity is unresolved.

### Bouncing particle motion: `0x51caa0` → `0x51ce50`

`0x51caa0` decrements lifetime and update timers, integrates position from velocity, and ray-tests movement. On a collision it reflects and normalizes the velocity, scales it based on prior speed, applies gravity/drag-like terms, and calls `0x51ce50` to scale the velocity vector. A final movement helper updates the position. Three external callers include `0x5fb8d0` and `0x6096b0`, which supports treating it as a reusable particle update. The exact record/class remains unnamed.

### Bounce-effect configuration: `0x51e9d0`

This method is called by three paths inside the `0x51fxxx` family. It copies two XYZ vectors into fields, reads `Elasticity`, `BoundRadius`, `LifeTime`, `BounceSound`, `ThrowSound`, `angle`, and `anglevel` settings, and initializes sound/angle data. It therefore configures a bounce-capable effect/object, but the owning type and runtime behavior should remain unresolved until `0x51fxxx` callers are read as a group.

## Deferred work

- Inspect the construction/vptr writers corresponding to the later destructor families at `0x522550`, `0x522a00`, and `0x525970`.
- Read `0x51b9f0`, `0x51c890`, `0x51dd70`, `0x51dea0`, and the `0x51fxxx` callers of `0x51e9d0` together before naming them.
- Revisit the data-driven object at `0x51a3c0` with the `0x56b930` loader and array destructor element sizes (`0x2c`, `0x18`).
- Keep the already named vector helpers `0x51ce50`, `0x51f590`, and `0x51fd50` as callees/anchors; this pass does not rename them again.

The supported subset is recorded in `tools/batch3c12-names.json` and emitted into `notes/re/catalog/swat-exe-functions.md` and `shared/swat_symbols.h`.
