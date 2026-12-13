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


## Phase 2: ILP2 module meters and curve geometry
All existing ILP2 module GR bars (inline and focus, including overview
mini-meters) now use GPU fills and the existing live samples. Any vertical
GR readouts use DirectWrite. GR-only ticks do not mark the CPU backdrop
dirty. The peak-adjacent GR remains compressor-only. No new plugin GR
capability is inferred; unavailable measurements remain unavailable.

EQ response and known legacy strip transfer curves now use antialiased
Direct2D path geometry with fractional coordinates. Paths are built only on
full rack paints, cached for all fast meter frames and discarded on a full
repaint, resize, or device loss. The EQ coefficient/sample cache remains
unchanged. Grids, labels, controls and plugin-curve-unavailable messages
remain in the GDI backdrop. If a geometry allocation fails, that curve is
drawn with the existing GDI path. Arbitrary XML-mapped FX still show the
existing unavailable message rather than a fabricated curve. The Master
MFD remains GDI in this phase.

Validate EQ/Pre curves at extreme gains and filter frequencies, gate step
edges, inline module meters, focus overview and expanded module meters,
bypass, changes of module selection and bank, popup layering, resize,
theme refresh, and GDI equivalence. Measure both rendering paths in the
same project. No performance improvement is assumed until measured.


## Phase 3: panners, knobs, parameter bars and static GPU cache
Inline/focus panner grids and dots use fractional Direct2D coordinates with
existing axis direction and input colors. Strip knobs use GPU ellipses and
indicator lines. PRE/EQ/send/cue slot fills, foreground slot text, encoder
parameter bars and readouts including Flip use GPU rendering. The GPU
curves and controls are composited into a premultiplied transparent GPU
bitmap on each full rack repaint and reused during meter-only frames. If
compatible target creation or drawing fails, render primitives directly.
The GDI device failure fallback remains. No extra REAPER API polling or
render thread. Control refresh cadence is unchanged. Rack wells, borders,
most labels and Master remain GDI. Check text clipping, panner polarity,
theme/role colors, all encoder pages, Flip, rack sliders, menu overlays,
blank channels, resize and both engines in the same benchmark project.


## Independent Channel Pre and Channel EQ
Both Independent Audio Tools products resolve by original name/bundle and
exact independent parameter signatures. PRE and EQ racks, encoders, Flip,
Master controls, automation grouping and same-product Q-Link target their
own processor. The EQ graph includes PRE filters with independent bypass
states; PRE focus displays filters only. Legacy combined products remain
supported. The install action provisions the dedicated pair on selected
tracks, PRE before EQ, skips legacy processors, validates I/O and rolls
back a newly added PRE if EQ fails. It does not migrate existing automation
or disable manually duplicated processing. Install the VST3s separately.


## Phase 4: native ILP2 and Master scenes
Normal ILP2 rendering no longer allocates or uploads a GDI framebuffer.
Ordered GPU scene includes backgrounds, existing gradient steps, borders,
labels, curves, sliders and knobs. Live peak, GR, fader arrows and gain
readouts composite separately. Master normal pages use the same engine
with 800x480 logical coordinates and GPU live metering. Its small GDI DC
is for coordinate mapping only. Routing/insert pickers, notices, soft-key
pages and special Master control page retain GDI temporarily. The existing
GDI fallback, refresh cadence, hit regions and PRE/EQ binding are retained.
No new render thread or REAPER API thread changes. Verify all layouts,
resize, theme, popup transitions, Master navigation, and performance.


## Consolidated Surface build (2026-12-13)
Merge main 3abd2ef51d2ead79d6988d3ae54c64c8fb4b62e2 into Direct2D d1e067a1ef50d646ff612234944a7da8fc922039. Main's newer four-cue Control
Room remote and MFD headers are incorporated verbatim. The older main
rack styling and two-row cue changes are already present in the more
recent modular/Direct2D UI, so that implementation is retained.
All standalone-channel-eq and plugin-edit-knobsets commits are already
ancestors of Direct2D. Existing MIDI control room mapping is unchanged.
The latest four-cue Control Room Diagnostic VST3 is a separate install;
older two-cue versions retain their original MFD controls. Verify cue
1-4 auditions, source stepping, level/mute/talkback, Mute All and legacy
mode on Windows alongside the separated EQ/PRE and display fallback.
