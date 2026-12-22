# Desktop Mixer — experimental first pass

This branch is based on `control-room-dock-panel` (01b5a4a). It adds a floating
native REAPER UI, not an audio engine, and preserves the existing hardware bank
and rack selections. The master track and protected ReaNuage Control Room
tracks are not ordinary desktop channel strips.

## Test installation

Use the Windows x64 Actions artifact from the desktop-mixer branch. Back up the
installed DLL and replace it with the new `reaper_csurf_nuage.dll` while REAPER
is closed. Existing surface settings are retained. Install the matching packaged
maps and scripts if needed; do not load two versions of the DLL together.

In REAPER's Main action list, run **ReaNuage: Toggle Desktop Mixer**. The same
action closes the window. The extension does not hide the native mixer; close
it manually to compare performance.

## Controls

- Scrollbar, horizontal wheel, or the overview bar: navigate visible mixer tracks.
- +/- or Ctrl+mouse wheel: adjust channel width.
- Rack tabs: choose and collapse one rack at a time. Drag the divider to resize;
  use the mouse wheel over the rack to scroll its slots.
- Fader: drag; Ctrl+click or double-click resets to unity.
- Pan: click to position, Ctrl+click to reset; right-click switches native
  balance/dual pan mode. Surround panner opens the existing FX editor.
- Click a channel label to select; Ctrl toggles and Shift extends the range.
- M, S, R and Mon: mute, solo, record arm and monitoring; automation mode opens a menu.
- Click FX to open the REAPER FX chain. Insert power buttons bypass; click an
  occupied insert to open its editor or an empty one to open the FX chain.
- Routing, sends, cues: click the destination to select a bus; power toggles mute.
- Pre/EQ/strip: mapped display values and existing plug-in editors; EQ and strip
  power controls use the existing mapping.
- VCA: choose a group and toggle follower flags.
- Control Room: toggle the existing panel.

## Acceptance checks

1. Open a session with at least 130 tracks and mixed stereo/surround channels.
   Scroll, resize, maximize, select tracks and compare the visible list to
   REAPER's per-track MCP visibility. Verify hardware banks are unchanged by
   mixer scrolling.
2. Adjust faders and pan, mute, solo, automation modes, arm and monitor.
   Verify edits appear in the native mixer; verify external changes read back.
   Test touch/latch automation, Q-Link, grouping and selecting across scroll.
3. Test adding/deleting tracks and changing project tabs while scrolling or
   dragging. Close/reopen and verify geometry persistence.
4. Compare process CPU and REAPER RT CPU with the native mixer closed, desktop
   closed, desktop open and both hardware meterbridges open. Meter target is a
   16ms UI timer, not a measured 60 FPS guarantee.
5. If Direct2D initialization fails the window shows an error; close/reopen or
   restore the previous DLL. No audio routing is created on window open.

## Deferred

Docking, multiple desktop instances, visibility selector/agents within the
window, independent visibility configurations, full inline rack parameter
editing and drag-and-drop, compressor GR beside peak meters, separate mixer
history, and full Channel Settings script launch. No unsupported audio
functions are implemented. Windows compilation and actual REAPER behavior are
separate verification steps.
