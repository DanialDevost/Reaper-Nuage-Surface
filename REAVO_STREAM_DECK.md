# ReaVo v0.21 — Monitor (first Stream Deck integration)

Use the existing tested SOOMFON SDK2 C# bridge v0.3 and its CCW
orientation.txt. Do not run the Node diagnostic/mock server while REAPER
is running this version: both use TCP 17890. No change to the bridge or
physical action assignments is necessary. The extension listens only
on IPv4 loopback, starts at plugin load and disconnects on unload.
If the port is occupied the extension remains usable normally; check the
REAPER console and restart REAPER after freeing the port.

The first layout is Monitor; the Xstream's separate monitor banks informed
this compact ReaVo layout, not a replica of its picture-key arrangement.
All actual names, values and on/off states come from the existing EVO
Control Room template and native CR functions. There are no routing or FX
creation actions. Missing or ambiguous controls are disabled. No proprietary
artwork is embedded. Blank/dim keys are inactive; the bridge draws its
current PNG-style diagnostic keys.

Portrait layout (3 columns, 5 rows):
  Speaker A | Speaker B | Speaker C
  Speaker D | Source    | Control Room/Studio 01
  7.1.4     | 7.1       | Stereo
  Mono      | Fixed     | Level
  Dim       | Mute      | Mode

Source opens the source pages: Main Mix/Sub 1–8, Aux 1–12 and External
(folder or individual receives where actually configured). Bottom row
is previous/next/back. Selection is exclusive for the selected destination.
Studio controls its own receive selection, mute and level. Speaker sets,
fold-down, Dim and Fixed affect Main only; they are disabled for Studio.
Fixed uses the existing reference level preference; configure it in the
monitor panel if not yet set. Level is explicitly armed/disarmed with the
LEVEL key (green when armed); the Artist Transport jog wheel then adjusts
the chosen destination in nonaccelerated dB steps. Changing destination,
entering Mode, engaging Fixed, switching project, using another wheel mode
or losing the bridge connection disarms it. The original jog mode remains
unchanged underneath. Fixed prevents arming Main level adjustment.
Mode opens a minimal selector; Monitor or Return returns to Monitor.
The other Xstream layouts will be implemented in future builds.

The network worker never calls REAPER APIs. A bounded queue of key-downs
is drained by REAPER's timer; reads and writes are on the host thread.
Only changed snapshots are sent. The v1 bridge messages are the existing
hello, keyDown, keyUp and layout messages; keyUp has no monitor action
in this first release. The listener allows one local client, rejects
browser Origin handshakes, nonmasked/oversized/unsupported frames and
does not expose a general REAPER action-command API. It is a local
compatibility endpoint, not an authenticated or remote-access API.
Reconnect resets navigation and clears pending key presses. No network
data is processed on the audio thread.

## Test
1. Close REAPER and stop mock-server.mjs. Install the v0.21 DLL as usual.
2. Start REAPER with the EVO template and the existing SOOMFON software.
   All fifteen buttons should show the Monitor layout automatically.
3. At a low monitor volume, verify each speaker set and source selection
   against the main monitor panel. Check exclusive selection and source
   banks. Confirm changing the panel updates the physical keys.
4. Check DIM, MUTE, Fixed (configured reference), speaker formats, and
   Studio/Main targeting. Use LEVEL to intentionally arm the wheel;
   jog, then press LEVEL again to return to the underlying edit/jog mode.
5. Test disconnect/reconnect, project switching, and pre-existing ILP2,
   Pad and Artist Transport functions.

Portable test reavo_deck_test verifies the RFC accept example, command
validation, monitor layout mapping, loopback bidirectional exchange,
ping/pong and reconnect. Windows compilation/test runs through the
existing GitHub Actions workflow; physical hardware still requires
the above live tests.
