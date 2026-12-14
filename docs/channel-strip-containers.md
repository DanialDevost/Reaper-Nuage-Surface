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
