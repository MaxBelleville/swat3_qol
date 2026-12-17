# Locked scanner and UI widget base

Static read of `swat_original.exe` with Ghidra 12.2 pseudocode, references, and
Rizin disassembly from the saved `swat-named129.rzdb`. The chosen callers make
both CRT roles and the constructor family clear.

## CRT scanner wrappers

### `0x62bd5e` — `SWAT_FN_CRT_FSCANF_LK_62BD5E`

This is the locked variadic file-scan wrapper. The Ghidra body calls
`0x62db32(FILE*)`, passes the stream, format string, and the address of the
first stack variadic argument to `0x62f831`, saves its EAX result, calls
`0x62db84(FILE*)`, and returns the saved result. The lock helper enters the
stream's critical section at `FILE+0x20` (or uses a CRT table lock for internal
streams); the unlock helper leaves the same critical section/table lock.

Caller `0x5d0dc0` parses `_woncountries.txt`, `_wonagerange.txt`, and
`_wonstateabbrev.txt`. Its formats include `%d %[^_]` and `%s %[^_]`, and it
repeats the call while the return value is 2. This establishes a two-conversion
assignment count and identifies the wrapper as `fscanf`-style; the lock helpers
and return preservation are also visible in Rizin assembly.

### `0x62f831` — `SWAT_FN_CRT_SCAN_FORMAT_CORE_62F831`

Shared conversion engine called by `0x62bd5e` and string-scan wrapper
`0x62a7b7`. It consumes an input stream/source, format string, and pointer to
variadic destinations. It parses flags, suppression (`*`), width, length
modifiers including `I64`, and conversions including characters, strings,
scansets, signed/unsigned bases, pointers, `%n`, and floating values. Input is
read/unread through `0x63028d` and `0x6302a7`; character-class tables and helper
`0x62ef00` govern whitespace and conversion classes. The local assignment count
is incremented only for actual assignments. The core returns that count, or
`-1` when input ends before a conversion/assignment, matching the callers'
observed count checks.

The complete body is 2,597 bytes in the saved Ghidra listing. Although an older
centrality inventory marked `0x62f831` as an analysis-merged blob, current
Ghidra identifies a coherent parser body with the two wrapper callers above;
the marker is stale for this target.

## UI constructor/destructor family

### `0x534ae0` — `SWAT_FN_CTOR_UI_WIDGET_BASE_534AE0`

Common UI widget base constructor. UI class loader `0x526a50` selects it
explicitly for `sprite` and `vfsprite`; derived `button`, `progress`, default
font, `pulldownmenu`, and other class constructors also reach it through
`0x537c10`, `0x538950`, `0x538ce0`, `0x53be10`, and sibling helpers before
installing their own final vtables.

Observed initialization:

- Starts from base vptr `0x65d6cc`, calls resource/list initializer
  `0x55fdb0(this, this+4)`, and stores its returned slot at `this+8`.
- Initializes position words at `this+0x28/+0x2c` from the two integer
  constructor arguments. Initializes rectangle words at `this+0x60..+0x6c`
  as `(x, y, x+1, y+1)`.
- Clears several state slots (`this+0x30`, `+0x34`, `+0x5c`, `+0x84`,
  `+0x8c`, `+0x90`, `+0xb8`, `+0xbc`) and sets small defaults at `+0x38`,
  `+0xa4`, `+0xa8`, `+0xb0`, and `+0xb8`. Stores `0x7f7f7f` at `+0x88`.
- Calls `0x555bd0(0x14)` and installs embedded vptr `0x663ae4` at `this+0x90`;
  final base vptr becomes `0x663a44`.

The paired base-family destructor is the existing
`SWAT_FN_DTOR_6649C8` at `0x54bd10`. It conditionally releases the object in
`this+0x4c`, closes heap/list scopes associated with slots at `this+0x44` and
`this+0x20`, calls the matching resource/list cleanup `0x55fe10(this)` when the
manager is active, and clears `this+4`. Its vptr sequence starts at `0x6649c8`
and unwinds through subobject vptrs to base `0x65d6cc`; this is a base-family
pairing, while derived widget classes use different complete-object vptrs.
The ctor/dtor symmetry is visible in `0x55fdb0`/`0x55fe10` and the slot at
`this+8`.

`0x54c840` is a short destructor thunk that installs vptr `0x664ad0` and calls
`0x54bd10`; `0x54bcf0` is the scalar-deleting wrapper. The loader's derived
constructors and these destructor entries show how the shared base is used.

## Readback and evidence limits

Rizin project readback confirmed all three names after the batch delta. Ghidra
provided direct callers, pseudocode, data references, and decompile sizes;
Rizin disassembly confirmed the wrapper's variadic stack-address and saved-EAX
behavior. No runtime execution was used. The precise semantic names of the
widget's individual integer state fields remain undecoded; offsets above record
only the observed writes and cleanup accesses.
