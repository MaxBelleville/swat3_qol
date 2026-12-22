# UI widget constructor and destructor family

## Factory evidence

The follow-up destructor/callback pass for `0x537000–0x547000` is documented in [widget-continuation-537000.md](widget-continuation-537000.md), including the vptr cleanup pairs and container layout callbacks.

The class factory at `0x526a50` dispatches its class-name tags to concrete widget construction paths. The named paths in this batch are:

| Factory tag | Entry | Result |
|---|---:|---|
| `button` | `0x537c10` | Initializes the button-widget base; also used by textbutton and togglebutton construction |
| `progress` | `0x538950` | Progress widget, final vptr `0x663c40` |
| `text` | `0x538ce0` | Text-widget base, final vptr `0x663ce0` |
| `edittext` | `0x539860` | Edit-text widget, calls the text base constructor and installs vptr `0x663d90` |
| `textbutton` | `0x53a9b0` | Calls button and text base constructors; final vptr `0x663e38` |
| `container` | `0x53b320` | Container widget initializer; final vptr `0x663edc` |
| `pulldownmenu` | `0x53be10` | Pulldown-menu widget, also initializes its manager subobject; final vptr `0x663f7c` |
| `togglebutton` | `0x53ee30` | Calls the button widget initializer; final vptr `0x664174` |

Factory branch for `semaphorebutton` constructs inline by calling the button initializer and then installing vptr `0x6639a0`; it has no separate constructor entry in this list. `sprite` and `vfsprite` use the shared UI base constructor `0x534ae0` and were already identified in batch 3C-4.

## Destructor correction and relationship

`0x534c10` is a shared UI widget **destructor**, not a constructor. Its work includes resetting the object vptrs, clearing matching UI globals, releasing an optional resource/list at `this+0x34`, cleaning manager/scope state, releasing the object-held resource at `this+0x20`, and conditionally notifying the active UI manager. It is reached by many sibling widget destructors. Its prior `SWAT_FN_CTOR_534C10` symbol was mislabeled and is corrected here.

The progress vtable at `0x663c40` points to deleting destructor `0x5389a0`; this wrapper calls `0x5389c0`, and frees `this` through `0x555aa0` only when the low delete flag is set. `0x5389c0` installs the progress vptr and chains to base destructor `0x534c10`.

## Constructor call relationships

- `0x537c10` calls base constructor `0x534ae0`, then clears the button-specific virtual slots. Its callers include factory `0x526a50`, textbutton `0x53a9b0`, and togglebutton `0x53ee30`.
- `0x538950` calls `0x534ae0` and installs progress vptr `0x663c40`.
- `0x538ce0` calls `0x534ae0`, resolves `default_font`, and installs text vptr `0x663ce0`. It is reused by edittext and textbutton constructors.
- `0x539860` builds from the text base and initializes edit timing/state (including `timeGetTime`).
- `0x53a9b0` composes button and text bases before installing textbutton vptr `0x663e38`.
- `0x53b320` initializes from the UI base and installs container vptr `0x663edc`.
- `0x53be10` initializes from the UI base, creates/initializes a manager subobject, then installs pulldown-menu vptr `0x663f7c`.
- `0x53ee30` composes the button initializer and installs togglebutton vptr `0x664174`.

Class labels are read from the factory's string comparisons; constructor labels are corroborated by final vptrs and call relationships. Ghidra 12.2 pseudocode and Rizin call/data references were used. `0x69e5f8` displays as UTF-16LE `text` in Rizin.
