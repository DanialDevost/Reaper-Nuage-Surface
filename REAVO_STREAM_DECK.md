# ReaVo v0.22 — Xstream-inspired Monitor mode
Use the working SOOMFON SDK2 C# bridge v0.3 with its CCW orientation.
Stop the old diagnostic server before starting REAPER: the native local
WebSocket listener occupies TCP 17890. No bridge rebuild is needed.
No third-party artwork is included; the Pad reads its existing local softkey art.
 
## Artist Transport — fixed keys
In EuControl assign the six softkeys MCU F1–F6 (MIDI channel 1, note-on
0x36–0x3B; note-off or velocity zero on release). Only Artist Transport
input receives these commands; QCon knobset/function keys are unchanged.

* F1 BLUE: momentary modifier; BLUE+ENTER toggles DIM, BLUE+MONITOR toggles
  monitor mute when Monitor mode is active.
* F2 MODE: show/close the mode selector on the deck.
* F3 ENTER: close the mode selector; outside Monitor, finish an active wheel
  undo group. No other contextual confirmation is implemented yet.
* F4 ZOOM: toggle between zoom and the previous underlying wheel mode.
* F5 MONITOR: enter/leave Monitor mode, restoring ordinary Pad and wheel
  operation on exit. The first bridge connection opens Monitor automatically.
* F6 GO TO: native timecode input dialog; enter HH:MM:SS:FF.

The ordinary transport, jog and QCon paths are unchanged. The Monitor
wheel adjusts the chosen listening destination by 1 dB per tick; Fixed
blocks changes and consumes jog rather than editing the project. The
fixed Zoom key temporarily overrides monitoring level adjustment.

## Pad
Existing F1–F10 softkey positions become exclusive source selectors.
F11/F12 move between MIX/SUB, AUX 1–6, AUX 7–12 and EXTERNAL. Actual
track names/available receives and active flags come from the EVO template.
Touch controls in the center choose the four speaker sets, four fold-down
formats, Main/Studio, Fixed, Dim and Mute. Monitor volume and peak meters
are displayed in the center. The existing track selector below remains.
Studio controls independent sources and level; Main-only controls are disabled.
Outside Monitor, the ordinary channel Pad is restored.

## Deck
Portrait 3x5:

    L   C         R
    Ls  LFE       Rs
    Lrs CLEAR     Rrs
    Ltf SOLO/MUTE Rtf
    Ltr MON MUTE  Rtr

The 12 channels use the detected output parameters of the existing online
and enabled ReaSurroundPan on the Control Room destination. It must report
the standard 12-output format. No FX is inserted, enabled or replaced by
ReaVo; rendering, mix and stem tracks are never written. Keep the monitor
panner after the fold-downs. The mask is additive in either mode.
CLEAR restores all outputs and unlocks switching between Mute and Solo.
The mode button is locked until the current mask is cleared.
If every output provides a native mute parameter, use those directly.
Otherwise Mute uses complementary native output solos; the last remaining
audible channel cannot be muted individually in that fallback, because zero
native solos means all outputs play. Use MON MUTE for total silence.
The existing Control Room panel's solo buttons share these parameters;
in fallback Mute mode they will show the complementary solo mask.
The speaker layout is disabled if the panner is offline, bypassed, ambiguous,
not 12-channel or not recognized. The mode starts in Solo on project change.

The fixed Mode selector has placeholders for Quick Edit, Mix MM, Macro and
Automation; Edit MM currently restores ordinary Pad/jog but has no deck commands.
There is no full edit mode implementation in this release. Normal Pad
channel selection and ILP2 functionality remain unchanged.

## Test
At a low listening level, verify F1–F6 note assignment and BLUE release,
then select sources via Pad touch and F keys. Confirm speaker mask and
level feedback with the native FX window and monitor panel; verify all
12 output labels against the actual speaker connections. Test CLEAR,
mode switching, complementary mute, global mute, Fixed, Zoom override,
disconnect/reconnect, project changes, ordinary Pad and ILP2.
