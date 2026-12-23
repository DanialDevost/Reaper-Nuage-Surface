# ReaVo v0.15 – original local Pad artwork

Install the DLL as before. Place the original, unmodified Dream II.zip and
MFX4.zip in the same `UserPlugins/ReaNuage_Assets` directory as the ILP2
artwork. The DLL reads the original bitmaps directly from both archives.
It also accepts archives alongside the DLL or extracted Dream II and MFX4
folders under either asset directory. The optional [XynergiPad] AssetDirectory
setting in ReaNuage_Windows.ini overrides the first search location
(default: REAPER resource path/ReaVo/PadAssets).

Restart REAPER or press Reload Art in the lower-right softkey. AssetStatus
in the INI reports whether all required images were found. Missing images
use procedural fallbacks; no artwork is embedded in the DLL or packaged.

The inferred 971x237 screen contains a 779x171 centre, using the native widths
of the MFX4 graph (137), signal path (291), multichannel meters (140) and
info panel (211). The upper/lower key strips use Dream II artwork. Eight
parameter positions flank the centre; EQ frequencies appear on the left,
gains on the right, highest band first. Exact active screen coordinates are
inferred from the supplied screenshots and bitmap dimensions, since the
Layout.txt declares remote IDs rather than pixel coordinates.

The key labels currently select existing ReaVo processing pages rather
than implement all original contextual editing commands. Live track name,
volume, meter, input, channel count, timecode, range length, mute, solo, arm,
bus and parameter controls use REAPER host bindings. Other original indicators
that have no mapped native state are displayed inactive. The Pad startup and
ILP2 paths retain v0.14 behavior. Real hardware and REAPER runtime validation
remain necessary.
