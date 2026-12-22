# ReaEVO ILP2 preview
Base: ReaNuage desktop-mixer commit 7600ccb42603bfc061b39e48e81073169c449585.
This experiment is deliberately a display-only fork, not a new control mapping. The DLL keeps its existing filename and surface registration; replace the original DLL for a test (do not load both). Back it up first. Existing focus, plugin editing, routing menus, desktop mixer, MIDI, banking and state remain inherited.
Inline:
- Meter-first layout, separate dB scales, channel-width-dependent bars and numbered lanes (actual host channel count, not guessed speaker positions).
- Fixed-height pan / EQ / dynamics plot; use current knobset and existing response code.
- Track color marker, track name, input route, encoder rotary, readout and push-switch state.
- Drag the meter/plot divider to resize; normal inline mouse rack gestures are removed, since racks are not shown.
- Original procedural UI in both GDI and Direct2D. No Fairlight artwork is bundled. The separately supplied archive contains corresponding ILP2 Pan, EQ, Dynamics background files, channel backgrounds, standard/alternate panel PNGs, knob state BMPs and meter artwork; exact graphics require explicit reuse permission. This prototype does not install or consume that archive.
- Existing knobset selection is shared across inline units; changing control logic is outside this pass.
- Dynamics transfer functions for some third-party module profiles are unavailable (existing renderer explicitly reports that).
