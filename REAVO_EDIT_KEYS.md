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
