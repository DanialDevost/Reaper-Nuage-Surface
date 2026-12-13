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
