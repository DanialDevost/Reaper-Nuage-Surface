# ReaVo v0.13 — standalone wide Pad preview

Based directly on reavo-v0.11. The control surface now opens a new Win32 frame and a dedicated centered canvas. It does not instantiate the prior Master MFD window or use its 800×480 navigation, model, input hit regions, or paint functions. Existing host binding helpers are retained, as are legacy non-window transport/control-room helpers. The ILP2 windows and hardware control mappings are untouched.

## Layout and assets

The supplied Dream II and MFX4 reference ZIPs contain a 971×237 startup bitmap, a 779×171 marquee, and eight upper/lower key and encoder remote IDs. The layout text does not establish the active LCD's complete pixel geometry. This preview uses 971×237 as an inferred logical canvas, not a claim of verified native operating resolution.

The interface is an original ReaVo design using dark blue-grey panels, amber selection and mint metering. No proprietary Fairlight textures or logos are distributed or drawn. An optional private reference directory can be set under [XynergiPad] AssetDirectory in ReaNuage_Windows.ini (defaults to REAPER resource path/ReaVo/PadAssets); the loader checks the dimensions of the supplied reference splash only, without rendering it. Extract the original archives there if desired; they are not required for this preview.

Resize or maximize the window: a centered child canvas fits the design aspect ratio with black margins. Window position and maximized state use their own XynergiPad settings section. Direct2D uses the existing renderer, with a GDI fallback if initialization/rendering fails.

## Preview features

- Seven independent processing tabs and contextual ALT/bank controls.
- Selected-track name, timecode, Mute/Solo/Arm, native Main/Parent send and eight sub-bus switches.
- Eight parameter controls; vertical drag, mouse wheel, fine adjustment with Shift; lower switch cells for available actions.
- Native level/trim, EQ, dynamics, Aux, panner, insert editor/bypass and pre controls using the existing GUID-validated host binding helpers.
- Native meter and EQ/pan/GR views. Unassigned buses are disabled; slots 13–20 are sub-bus sends.
- FX mode opens the existing native plugin editor; independent mapped plugin parameter pages, complete picture-key/soft-key protocol and legacy Master utility pages are not part of this preview.

## Validation
The added portable test checks the new canvas, controls, bus indexing and aspect-fit geometry. GitHub Actions compiles for Windows x64 and runs the portable/native tests. Test runtime with actual REAPER tracks and hardware before relying on the panel for production.
