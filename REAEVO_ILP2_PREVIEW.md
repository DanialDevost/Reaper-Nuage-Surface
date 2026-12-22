# ReaEVO ILP2 preview v0.2
Base: ReaNuage desktop-mixer commit 7600ccb42603bfc061b39e48e81073169c449585.
This experiment is deliberately a display-only fork, not a new control mapping. The DLL keeps its existing filename and surface registration; replace the original DLL for a test (do not load both). Back it up first. Existing focus, plugin editing, routing menus, desktop mixer, MIDI, banking and state remain inherited.
Inline:
- Meter-first layout, separate dB scales, channel-width-dependent bars and numbered lanes (actual host channel count, not guessed speaker positions).
- Fixed-height pan / EQ / dynamics plot; use current knobset and existing response code.
- Track color marker, track name, input route, encoder rotary, readout and push-switch state.
- Drag the meter/plot divider to resize; normal inline mouse rack gestures are removed, since racks are not shown.
- Optional user-supplied ILP2 graphic layer in both GDI and Direct2D; the approved geometry, dynamic data, and track ID remain unchanged.
- Place your authorized copy of **ILP2 Graphics.zip** beside the DLL, or in **UserPlugins/ReaNuage_Assets/**. No need to extract. The loader also accepts individual extracted files directly within ReaNuage_Assets or its ILP2 Graphics subdirectory. Restart REAPER after adding/replacing artwork.
- Used assets: small Pan, EQ and Dynamics backgrounds; ChannelMode Meter Background; first tile of ILP Std Blank; coloured rotary sprites, selected variants, and generic disabled knob.
- Missing or invalid graphics fall back individually to procedural rendering. The original archive is not included in the public repository or build.
- Knob angle is quantized to 5-degree steps and rendered from the supplied sprite, with a circular alpha mask. Curves and meters still use the live host data.
- Existing knobset selection is shared across inline units; changing control logic is outside this pass.
- Dynamics transfer functions for some third-party module profiles are unavailable (existing renderer explicitly reports that).
