# Experimental Direct2D display engine

Base: standalone-channel-eq, 1e032fb7e4642f7f395eaef642b95f8e397abfe1.
This branch does not modify the stable branches. Windows x64 only.

## A/B mode
Close REAPER. In ReaNuage_Windows.ini beside reaper_csurf_nuage.dll, add:
    [Display]
    Engine=Direct2D
Direct2D is the default on this experimental branch. Set Engine=GDI and
restart REAPER to select the original renderer. Existing window settings remain.

The two ILP2 windows use hardware-only Direct2D HWND targets at physical
pixel coordinates. Peak bars and compressor-only side GR are drawn natively
from the existing sampled pixel state. The old GDI rack artwork is retained
in a 32-bit DIB, uploaded in full on a rack redraw and only in changed
CPU-rendered regions between redraws. Meter-only changes do not upload the
backdrop. DirectWrite is used for peak scale numbers. Master MFD, other
module GR indicators, controls, EQ graphs and panners are still GDI.
No new audio-thread/host API calls, and no new rendering thread yet.
Routing menus temporarily use GDI to preserve z-order. Resize recreates
device resources. GPU failure falls back to GDI for the session and reports
a debug message. The existing nominal 16 ms meter tick is unchanged.

## Validation
Use the same 130-track project, bank, window size, theme and playback range
for GDI and Direct2D. Record REAPER process CPU and real-time audio CPU,
existing PerfLive/PerfBlit diagnostics, GPU utilization and frame cadence.
Verify inline/focus metering (mono/stereo/multichannel), compressor-only side
GR, theme changes, bank changes, empty strips, plugin editing, routing popup,
resize/maximize/hide/show, and shutdown. Compare visual scale readability,
gradient, GR and interaction. DirectWrite/GDI text rasterization and GR
gradient sampling may look slightly different.
The Windows build and actual performance must be verified before merging.
