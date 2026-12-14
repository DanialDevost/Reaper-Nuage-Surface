# Native Channel Strip containers

REAPER 7.06+ is required. The container must be a top-level serial FX
container with renamed_name exactly "ReaNuage Channel Strip". PRE stays
outside. Roles 0,1,5,2,3,4 are Gate, Comp, EQ, Tools, Sat, Limit.
P_EXT:ReaNuage_StripOrder stores all six roles, including empty slots;
the actual order of populated children is authoritative.

Install scripts in REAPER/Scripts/ReaNuage and load the Create channel
strip containers action. Existing contiguous stereo mapped processors
are moved by GUID with native REAPER APIs; existing processing order
is preserved. New strips default to the requested order, available
mapped dynamics default bypassed, EQ fixed. No automatic conversion of
existing mixes or multichannel pin routing. Manual multichannel
containers can be resolved and reordered, but automated replacement
is limited to two-channel containers pending pin routing tests.
Use a backup/test project. Check FX GUIDs, envelopes, sidechains, pins,
signal order, bypass, Q-Link, Flip, automation gestures, metering,
Master and UI drag in both engines. Reordering while playing is blocked.
Older loose strips remain supported; they cannot be reordered by this UI.

Setup/Inspector scripts use the same role IDs and metadata. The Inspector
update is based on the available v0.3 script (file named v0.2); other
unavailable local revisions are not incorporated. 

## Channel Focus module layout
The Focus dynamics cards now use the explicit ChannelSettings Knob row/column
and Switch anchor entries in the shared XML for every mapped processor.
Intentional blank cells remain blank. All mapped knobs are displayed even
if they are not assigned to a hardware encoder on the current layer.
Anchored switches sit beneath their own knob; hit testing uses the same
positions. Graphs and GR remain above the control grid. The Focus Encoder
normal/alt mappings and Inline assignments are unchanged. Legacy combined
strip fallback uses the original normal-layer layout. Verify ReaComp's
empty third-row left cell, Makeup on the right, and anchored Auto Release,
Auto Makeup and Filter Preview switches, including after module replacement.

## Compact inline Strip rack
Expanded inline module bodies show only supported live GR and up to the first four ChannelSettings Knob entries in row-major order, arranged in a fixed 2x2 grid. Missing controls remain blank; shorter modules are not padded with invented controls. No anchored switches or extra encoder-mapped controls are drawn. Header bypass/type controls, hardware mapping, Channel Focus and Channel Settings are unchanged. Legacy combined modules retain their first four existing knob bindings.

## Native panner fallback
When ReaSurroundPan is absent, PAN page 1 uses REAPER's current native
mode: balance, stereo pan/width, or dual pan left/right. Inline Alt
selects the second available control; Focus and Master PAN expose the
same controls independently. Encoder push resets center, width +100%,
or dual left/right to their default extremes. Other surround-only
pages remain unavailable. Flip uses the same native binding and mode
validation; feedback uses GetTrackUIPan. SetTrackUIPan/SetTrackUIWidth
are loaded dynamically; writes are native UI operations, with ganging
suppressed and explicit Q-Link for matching native semantic controls.
No changes to track pan mode or ReaSurroundPan behavior. Dual-pan UI API
semantics, automation touch/write, and mixed-mode Q-Link need live tests.
Master surround graph drag remains surround-only; use native PAN cells.

## Master track: meter only
The project Master is not a surface strip and never occupies a fader, even when visible or positioned first/last in REAPER's mixer. Channel View agents and feedback operate on regular tracks only and leave native Master visibility untouched. Channel Focus/Inspector/Channel Settings/strip setup use regular-track selections only. MFD Main meter reads the real Master output independent of selection and is labeled MASTER LEVEL; other graph pages retain selected-channel meters. The monitoring-FX Control Room connection remains intact. Explicit envelope-category controls exclude Master; native project-global automation override and host actions retain REAPER semantics. Test zero-track projects, bank boundaries, hidden/visible master, selection-follow, meter refresh, and Control Room separately.
