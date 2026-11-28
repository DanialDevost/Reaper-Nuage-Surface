# ReaNuage Surface v0.1

Native Windows x64 REAPER control surface derived from Reaper-EVO-Surface v0.4v. Two independent eight-channel windows for dual QCon Pro XS and Artist Transport.

- Live theme background and text via GetThemeColor.
- Overview, closed rack headers, colored channel names, pan graphs, orange +3 dB peak meters, fader indications and one encoder row.
- ALT changes the displayed assignment using the inherited engine.
- Independent MIDI and window INI files; right-drag moves and double-click maximizes/restores.
- Existing MCU banking, faders, transport, MIDI selection, reset and legacy encoder mappings retained.

First-pass limitations: rack headers are visual only; meter taper and parameter hues are provisional; AIR EQ mappings remain until the Nuendo Channel Strip VST3 is integrated. Focus mode retains legacy encoder assignments, not the dedicated single-channel layout. Hardware button layers still follow EVO. No external artwork required. Windows build and hardware validation are required.

## Installation
Download the Windows x64 artifact from Actions after successful build. Extract `reaper_csurf_nuage.dll` to REAPER's UserPlugins directory, restart REAPER and add ReaNuage under Preferences > Control/OSC/web. Configure the MIDI ports. Do not assign identical physical MIDI ports to EVO and ReaNuage concurrently.
