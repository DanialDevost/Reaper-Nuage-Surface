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
