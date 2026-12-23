# ReaVo v0.12 – Pad touchscreen

This replaces the channel-facing Master MFD page with an original ReaVo touchscreen inspired by the workflow of the legacy standalone Xynergi Pad. It starts in Path mode. Existing Master utility pages (transport, track list, automation, control room, soft keys and fader utilities) remain available in the top navigation. ILP2 rendering, banking, and MIDI control are unchanged.

- Path: track level, trim, pan, polarity, Main/Parent and eight sub bus states. Slots 1–12 are aux; slots 13–20 are sub buses. Bus keys toggle existing sends only, and unassigned slots are disabled. The native ReaVo routing manager configures destinations.
- EQ: gain/frequency and type/Q pages, band switches and EQ response graph.
- Dyn: five module pages, ALT layer, module-type selector and live gain reduction when supplied by the module.
- Aux: levels/pan for sends 1–8 and 9–12, on and pre/post switches.
- Pan: native or surround controls and views; native stereo mode buttons.
- Plug-ins: choose an insert bank, touch an occupied slot to enter its independent parameter pages. Uses existing ReaNuage plugin maps if present or host parameter order otherwise. Choose replaces/inserts through existing protected-slot picker; Editor opens the native FX window. Back returns to the insert list.
- Pre: existing channel pre controls and filter graph.
- Touch/drag vertically on a rotary control, or mouse wheel; Shift is fine adjustment. Switch cells act on release. Move/Max and existing saved window geometry are retained.
- Selected track/native FX identification and send destination GUIDs are checked by the existing Master binding layer. The Pad never changes hardware knobset ownership.

The supplied Dream II and MFX4 archives were inspected privately: the layout references eight upper and eight lower soft keys; the BMP assets establish the channel/panner/processing/meter/timecode roles. This implementation has its own dark teal graphical treatment and does not load, copy or redistribute those proprietary files. No Fairlight hardware protocol emulation, plug-in GUI embedding, original picture-key map, or two independent physical ALT layers are included. The existing Master window's resizable 800×480 logical coordinate system is retained; the UI scales with the client area.

## Validation

Portable layout test covers bounds, non-overlap, and aux/sub-bus indexing. Windows Actions compiles the extension, runs the existing native tests and the new layout test, and packages the DLL if successful. REAPER runtime and controller integration still require validation on Windows using real host tracks and QCons.
