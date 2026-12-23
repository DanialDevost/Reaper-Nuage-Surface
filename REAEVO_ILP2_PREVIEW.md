# ReaEVO ILP2 preview v0.6a
Base: ReaNuage desktop-mixer commit 7600ccb42603bfc061b39e48e81073169c449585.
This experiment is deliberately a display-only fork, not a new control mapping. The DLL keeps its existing filename and surface registration; replace the original DLL for a test (do not load both). Back it up first. Existing focus, plugin editing, routing menus, desktop mixer, MIDI, banking and state remain inherited.
Inline:
- Meter-first layout, separate dB scales, channel-width-dependent bars and numbered lanes (actual host channel count, not guessed speaker positions).
- Fixed-height pan / EQ / dynamics plot; use current knobset and existing response code.
- Track color marker, track name, actual project track number, encoder rotary, readout and push-switch state.
- Drag the meter/plot divider to resize; normal inline mouse rack gestures are removed, since racks are not shown.
- Optional user-supplied ILP2 graphic layer in both GDI and Direct2D; the approved geometry, dynamic data, and track ID remain unchanged.
- Place your authorized copy of **ILP2 Graphics.zip** beside the DLL, or in **UserPlugins/ReaNuage_Assets/**. No need to extract. The loader also accepts individual extracted files directly within ReaNuage_Assets or its ILP2 Graphics subdirectory. Restart REAPER after adding/replacing artwork.
- Used assets: small Pan, EQ and Dynamics backgrounds; ChannelMode Meter Background; first tile of ILP Std Blank; coloured rotary sprites, selected variants, and generic disabled knob.
- Missing or invalid graphics fall back individually to procedural rendering. The original archive is not included in the public repository or build.
- Knob angle is quantized to 5-degree steps and rendered from the supplied sprite, with a circular alpha mask. Curves and meters still use the live host data.
- Existing knobset selection is shared across inline units; changing control logic is outside this pass.
- Dynamics transfer functions for some third-party module profiles are unavailable (existing renderer explicitly reports that).

## v0.3 native encoder strip
- Fixed 130 × 97 px tile and 37 × 37 px rotary bitmap. The cell is bottom-aligned, with adjustable meter/graph divider above the nameplate. No stretching; narrow strips use a matte fallback.
- Verified against the supplied original ILP2Layouts.xml: Pan red, Path/trim blue, EQ yellow, filters yellow2, dynamics cyan, Aux green. REAPER-specific insert pages use cyan by association. Title, rotary text and switch colours follow the original ColourTable.
- Encoder push switch uses the assigned function and true state reported by the inherited control logic; compact original-style procedural switch because the separate Switch BMPs were not in the supplied archive.

## v0.4 inline panel refinements
- Encoder tile fills the strip between its one-pixel dividers, scaled horizontally only; height remains 97 px, rotary remains 37 px.
- Removed the separate LED-colour bar; retain rotary family colours and live push switches.
- Navy nameplate with the existing track-colour marker; second line shows the host project track number, not input routing or the bank slot.
- Removed the outer graph frame and mode heading; existing Pan/EQ/Dynamics instruments still follow encoder focus.

## v0.5 inline meters
- Narrow discrete dark lanes on the strip surface rather than the broad channel-mode meter artwork.
- Dedicated 0 to -50 dB scale, upper-range emphasis, +3 dB headroom; green segments, amber near 0, red above 0.
- Stable stereo L/R and numbered multichannel lane labels. No assumed surround ordering.
- Cached segmented pixel strips in both GDI and Direct2D; peak sampling and focused/desktop meter behavior unchanged.

## v0.6 centered meter lanes and flat inline controls
- Center the meter lanes independently of their scale, with symmetric margins for multichannel groups.
- Use the shared REAPER/ReaNuage -60 to +3 dB conversion and 6 dB tick intervals, retaining segmented meter colours.
- Track name uses actual track colour (light neutral for tracks without custom colour). Remove left colour rail, inline selection outline and selected knob sprite.
- Replace encoder tile artwork with flat strip colour; rotary sprite, push switches, readouts and native height remain.

## v0.6a unified pan graph
- Both native channel pan and ReaSurroundPan use the same square face, coordinate mapping and red dot style. Native balance shows one dot and stereo/dual pan shows two dots on the front axis; surround inputs retain live X/Y coordinates.

## v0.7 audio structure
- MCU Path: trim on turn, native polarity on push, Main/Parent enable on Alt+push. No sub-bus selection on the ILP2 encoder. The master track has no assignable parent.
- MCU Aux: slots 1–8; Alt+Aux selects slots 9–12. Turn level, Alt+turn pan, push enable, Alt+push pre/post, Shift+push destination. The inherited sparse native mixer slot resolver preserves slot identity.
- Standalone top-level six-band ReaEQ renamed `Evo EQ` (bands 1–4 EQ, 5–6 low/high cut). The EQ graph is yellow. Inline pages 1–4 gain/Alt frequency, 5–8 gain/Alt Q, with supported XML switch equivalents.
- Named top-level `Evo Dynamics` container with ReaComp, ReaLimit, ReaGate. Inline pages 1–4 compressor, 5–8 limiter, 9–12 gate (Shift+F1–F4 for the last four); focus pages use the corresponding four physical encoders. Supported native parameters use the existing validated host-ID maps and response curves. Unavailable EVO-only controls are blank; no unrelated plug-in is substituted. ReaLimit release is a rate, not a time.
- FX instances are user-provisioned; the surface does not create them. The inherited desktop mixer and separate touchscreen panels are not fully migrated in this pass.

## v0.8 EVO selector row
- The eight MCU channel REC buttons are physical Blue, Path/Pan, EQ/Filt, Aux, Comp, Lim, Gate and Alt respectively, on both units.
- Hold Blue for Path, Filters, Aux B (9–12) and Plugin (insert selection/edit); otherwise the paired buttons select Pan, EQ, Aux A and Comp. Alt latches independently; encoder controls use its existing alternate parameter layer.
- Press an active selector again to cycle its pages; Alt+active selector cycles backwards, wrapping in both directions. Blue must be held when addressing an alternate knobset. In an active plug-in editor, Blue+Comp cycles the editor pages. F-key and previous/next commands remain available.
- Comp, Lim and Gate each have four inline pages and one focused page, rather than a combined twelve-page sequence.
- REC-row LEDs display selector/modifier state even on empty banks, not track automation state. The old MCU assignment buttons are inactive. Recording and automation remain accessible via REAPER and the separate touchscreen controls.

## v0.9 ReaVo surface mapping test
- Dedicated REC-row mode selectors, 2 Path pages, 4 Pan pages, 4 EQ pages,
  3 Filter pages and 6+6 Aux pages. Compressor/Gate 4 pages, Limiter 2.
- Channel Focus: two Path, four Pan, alternating EQ gain/frequency, three
  filter controls, 8+4 auxes, and one dynamics page per processor.
- Plain SELECT adds/removes; double press is exclusive; Alt cycles the
  channel automation mode; Blue toggles focus on that physical unit.
- Persistent functional overview uses native track data, FX list, processing
  curves and pan, with flat rotary control cells. Plugin mode inherits the
  FX insertion/editing and mapping system. User-provisioned FX only.
- Channel visibility actions are not registered; their native visibility
  mutation path is disabled. Replacement desktop mixer action is not
  registered or accessible through the surface action dispatcher.
- Experimental: native detector input, EQ output gain, band shape codes,
  multi-input divergence and focus gestures require a REAPER hardware test.
  Unsupported native parameters are blank rather than substituted.
- Existing legacy menu/desktop implementation remains in source but is
  not exposed as a registered desktop mixer action.

## v0.10 Channel Focus overview
- One horizontal signal-path overview, left to right: live level meter,
  dynamics/GR, Path, EQ, 16 insert slots, all 12 Aux sends, pan.
- Dedicated Channel Mode EQ/dynamics frames and full-size graph plates;
  preserve aspect ratio, match the EQ frequency/dB plot scales, use the
  161px pan background with live red dots. Artwork remains optional and
  external. Reuse individual supplied INS/Aux slot textures without
  stretching the original multi-row plate over a different row count.
- Native segmented meters use the existing fast GDI/Direct2D paths; monitor
  actual GR when the host exports it. Static dynamics transfer previews
  remain unavailable for unmapped native plugins; no invented curves.
- Keep native-height colored encoder cells and existing v0.9 MIDI mapping.
- Added portable geometry tests for aspect ratio, bounds and section order.

## v0.11 Master in the surface bank
- Respect GetMasterTrackVisibility (MCP hidden bit) and the active project's
  mixrowflags right-side bit, independently of TCP visibility.
- Include the Master once, before or after the native visible MCP channels.
  A master-only project is supported; hidden Master uses no strip.
- Enable Master selection and channel focus, preserving native routing guards.
  Master is not a source for Q-Link propagation to ordinary tracks.
- No Master channel-width, bus-format or routing edits.
- Hardware and actual REAPER project-tab placement still require live tests.
