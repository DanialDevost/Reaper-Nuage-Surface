# ReaVo v0.19 — keyboard and softkey foundation

Install the Windows x64 DLL as in v0.18.2, retaining the existing local Pad and
Evo artwork. No original artwork is distributed. Restart REAPER, back up your
keyboard shortcuts (Actions > Show action list > Import/export), and import
`ReaVo-v0.19.ReaperKeyMap` into the Main section. Inspect conflicts first;
existing user mappings are not overwritten by the extension itself.
Bindings assume a US/Canadian QWERTY keyboard. The physical equals/plus key
banks down without holding Shift. The shifted plus key can be mapped manually
if preferred.

| Key | Action |
|---|---|
| 1–9, 0 | Select/toggle bank slots 1–10 |
| Shift + 1–9, 0 | Select an inclusive range, including across banks |
| Double press | Exclusive select of the same actual channel within 350 ms |
| Minus | Previous Pad bank |
| Equals/plus key | Next Pad bank |
| Backtick | Select all eligible tracks |
| F1–F6 | PATH, EQ, DYN, AUX, PAN, FX |
| F7 | PRE |
| F8/F9 | Previous/next parameter page |
| F10 | ALT parameter layer |
| F11 or Escape | Home / Editor (reset page and ALT) |
| F12 | Reload local Pad artwork |

Touch and action-list invocations use the same dispatch. Track numbers and
colors are native REAPER values; white outlines indicate selection. Pad
banking is independent of the QCon bank. The same Control Room protection
predicate excludes Control Room and Outputs from the Pad. The master remains
on the existing Pad meter and is not a numbered selector slot.

Six separate actions named `ReaVo: MegaMode - PROJECT/SETUP/MONITOR/RECORD/MIXER/EDITOR`
are available to map to the Artist Transport's six softkeys. These currently
switch the shared mode indicator; the Pad's working channel controls remain
available in all modes until mode-specific menus are implemented. No fixed
letter-key editing actions or new transport MIDI assignments are installed
in this foundation release.

The existing stopped-Jog Auto Select starts enabled. It selects items under
the edit cursor on selected tracks when jogging and on Pad channel-selection
changes in Jog mode. Existing Auto Select toggle remains available for manual
override. It does not continuously replace manual item selections or follow
playing audio. Native REAPER and user-selected item editing remain intact.

## v0.20 — fixed Editing keys

Import the new `ReaVo-v0.20.ReaperKeyMap` after replacing the DLL and restarting.
It includes all 36 unchanged v0.19 bindings plus 39 new commands. The letters
are registered Main-section actions; no global keyboard capture or forced
shortcut assignment. Back up shortcuts and review collisions before import.

| Key | Function |
|---|---|
| Q / W | Native undo / redo |
| E | Render dialog; choose **Selected media items** as source for exporting clips |
| R / T / Y | Insert media dialog / track manager / media explorer |
| U / I | Split selected clips at edit cursor / toggle clip mute |
| O | Native Auto trim/split (remove silence) dialog |
| P / Shift+P | Next / previous take |
| [ / ] / backslash | Peaks display settings / selected clip take FX chain / item gain wheel |
| A / S | Native paste at edit cursor / return to Jog |
| D / F | Mark time-selection start / end at edit cursor (From / To) |
| G | Clip mode: object selection and Jog; Auto Select if enabled |
| H / J | Head / tail trim wheel |
| K / L | Toggle mute / solo of selected ordinary tracks |
| Semicolon / Shift+semicolon | Toggle live razor selection wheel / clear time selection |
| Z | Rename active takes of selected clips |
| X / C | Native item-only Cut / Copy |
| V / Shift+V | Fade-in / fade-out wheel |
| B | Move/nudge wheel |
| N / Shift+N | Head/tail trim wheel |
| M | Toggle object selection wheel |
| Comma / Period / Slash | Toggle item lock / insert marker / toggle repeat |
| Delete | Erase selected clips |
| Tab | Quick zoom |

Artist Transport uses the existing shared wheel mode; turn the wheel after
V/B/N/H/J/backslash, use S or G for Jog. Existing Alt vertical Move and
Shift+Alt slip gesture remain available. M latches object select; semicolon
starts/stops the existing razor range gesture; S/G return to object mode.
From/To use the native time selection, independent of razor rectangles.
Whole-clip actions are blocked in razor mode until returning to object mode.
The apostrophe All Layers position is intentionally left alone: native
REAPER take/lane handling is not equivalent yet.

Item-only operations require selected items; protected Control Room items
and locked items block modifications. Copy can use locked items; comma can
unlock them. Native clipboard paste retains REAPER's own clipboard semantics
(including existing native track clipboard data). Select ordinary destination
tracks before import/paste. Track mute/solo target the selected ordinary tracks.
No edit is triggered on project load. For clip editing, stop transport first;
marker, repeat, and track mute/solo work during playback. Auto Select remains
the existing stopped-jog behavior and is not a background selection poll.
Most native actions are resolved by exact English action name; unavailable
commands fail closed and report the name. The take FX chain is not a dedicated
clip EQ yet; no automatic FX insertion. Dedicated contextual Pad menus,
range-aware cut/copy/erase and All Layers functionality are deferred.

## v0.20.1 — approved PERIBOARD-422 layout and edit-to-cursor

**This section supersedes the v0.20 mapping above.** Import
`ReaVo-v0.20.1.ReaperKeyMap` after replacing the DLL. The number and
function rows remain unchanged. If v0.20 was imported, accept conflicts
for the corrected key assignments (back up your prior mappings first).
The old v0.20 action IDs are retained, including unbound legacy actions.

| Key | Function |
|---|---|
| Backspace / Shift+Backspace | Undo / redo |
| Q / W / E / R / T / Y | Cut / Copy / Export / Import / Track Manager / AudioBase (Media Explorer) |
| U / I / O / P | Split / Mute Clip / Gate (remove silence dialog) / next take |
| [ / ] / backslash | Wave / Clip FX / Clip Level |
| A / S / G | Clip / Head / Tail selection and normal jog |
| D / F / H | From / To / Paste |
| K / L | Mute / Solo selected tracks |
| ; | Razor selection |
| Enter / Delete | Erase / Delete whole selected clips |
| Z / X / C | Track Sel (select tracks owning selected clips) / Blue (Pad alternate layer) / toggle time range |
| Caps Lock | Same range action as C (Windows/REAPER key handling may vary) |
| V / B / N | Fade-to-cursor / Nudge / Trim-to-cursor |
| , / . / / | Edit Safe (item lock) / Add Mark / Loop |
| Space | Play / Stop |
| Left / Right | Jump to previous / next item edge on selected tracks |
| Up / Down | Zoom in / out |
| Tab / Insert / J / apostrophe / M | Play Menu / Insert / Solo Master / All Layers / Edit Set — reserved for dedicated implementation; report unavailable |

The corrected keymap includes each agreed physical slot. The five reserved
commands intentionally do not silently perform a different operation.
Dedicated contextual menus are still to come. Rename and Quick Zoom remain
available as unbound ReaVo actions. Blue uses the Pad's existing ALT layer
until a separate Blue menu is implemented. Range toggles native time
selection visibility (C/Caps); From and To set the endpoints.

### Fade and Trim
* A chooses nearest edge automatically from the focused intersecting clip
  (fallback: first intersecting selected clip; midpoint tie = head).
  S explicitly chooses Head; G explicitly chooses Tail.
* V/N immediately fade/trim to the edit cursor, then arm the corresponding
  Artist Transport wheel mode. Shift+V/N explicitly use the tail.
* Only selected clips intersecting the cursor are captured. Their identity
  and edge stay fixed through the gesture. Abort if a target is locked,
  protected, missing, or has no valid remaining duration. Non-intersecting
  selected items are not intentionally operated on; native trim/nudge
  honors REAPER's own grouping/ripple behavior.
* The Pad Help field displays FADE HEAD/TAIL or TRIM HEAD/TAIL.
* Native trim action names are resolved exactly. The initial fade uses
  native fade-length properties; auto fade on the edited side is disabled.
  Native trim and nudge preserve REAPER's take/source handling.
* Initial edit and wheel adjustment use one undo block while the gesture
  stays active. A/S/G, Escape/F11, another action, mouse interaction,
  changed item selection, project change or transport start end the gesture.
  Backspace closes the gesture and invokes native undo.
* Cut/Copy/Erase are whole-clip operations in A (Clip) only. The partial
  head/tail clipboard menus are deferred, so S/G never silently erase an
  entire clip. Native razor-range operations likewise remain separate.

Test with disposable items before using on a live project. A Windows x64
build and portable mapping/edge-choice tests do not validate runtime REAPER
native trim, item grouping, MIDI jog or undo behavior.

## v0.20.2 — trim-to-cursor reliability

The v0.20.1 keymap is unchanged and is included for new installations.
Trim now uses REAPER's documented ApplyNudge absolute-set mode, in seconds,
with the same native left-trim/right-edge operation as the jog adjustment.
It no longer depends on enumerating English action labels. The initial trim
does not snap, and the resulting edge is checked against the edit cursor.
If the item already starts/ends at that cursor, the wheel is simply armed.
When no items are selected, existing Auto Select in Jog mode gets one chance
to find clips on the selected tracks. No automatic fallback if manually
selected clips do not intersect the cursor.

Failures now report a specific cause (missing selection, cursor outside
selection, lock, protected track, missing API, invalid edge, or native
trim result) instead of the generic unavailable message.
