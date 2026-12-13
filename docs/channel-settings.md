# Channel Settings v0.15

Based on the latest accessible Channel Settings v0.14 source. Fixed 1333x561
window and the inserts, sends, direct routing, cue, and channel sections
are retained. The shared XML stores literal row and column geometry and
switch anchors. All ten mapped module types use that geometry, independent
of Focus encoder assignments. Drag headers to reorder the real serial
container. Module selection uses the existing shared setup/replace helper.
Separate PRE/EQ with slope controls; EQ response remains above the strip.
Mapped mouse edits use the same nonlinear coordinate transforms as C++;
matching selected container modules follow Q-Link when its registered
toggle is active, including absolute and suspend states. Native parameter
edit ends are issued by GUID. Peak gradient uses the REAPER theme and
-60..+3 dB scale; side GR is compressor only. No fabricated dynamics
curves for unmapped/unknown transfer functions; open plug-in for those.
Legacy combined strip retains its prior control rendering. Container setup
and automatic replacement retain the existing stereo-only safety limits.
Inspector e opens the packaged Channel Settings script by registered action.
Install all scripts together in Scripts/ReaNuage and the XML in
ReaNuage/Maps under the REAPER resource directory. ReaImGui required.
Windows CI builds the DLL and validates C++ XML; interactive ReaImGui,
drag/drop, automation and routing must still be verified in REAPER.

CI additionally syntax-checks all packaged Lua scripts and tests the shared XML layout and curve transforms using Lua 5.4. Module GR stays above the knob grid, matching Channel Focus. Runtime host behavior remains unverified.

## Inspector E launcher
The channel-header E button registers and invokes the packaged Channel
Settings v0.15 ReaScript, never TrackFX_Show. A running instance receives
a nonpersistent focus request instead of being invoked again. If the
script is missing, the Inspector reports the missing file; it does not
fall back to opening any plug-in. Individual insert/module edit buttons
remain unchanged. Verify first launch, repeated E, close/reopen and
selection following in REAPER.
