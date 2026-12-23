# ReaVo v0.18 – EVO Control Room

Use the provided EVO Control Room track template. ReaVo discovers the hierarchy
by names and direct parent relationships; absolute track indices are not used.
No routing, hardware outputs, FX pins or plug-ins are created.

Actions: **ReaVo: Show monitor control panel** and **ReaVo: Show compact monitor level**.
The second window can dock independently. The source target button switches
between Control Room and Studio 01; each destination has independent receives.
The monitor source selector mutes other recognized receives before opening the
selected one, never the source track itself. External sources are presented as
one combined source if the template has only the folder receive; separate
direct receives, when present, appear as separate buttons.
Speaker sets switch via existing track mutes. The four named channel mappers
switch exclusively, with DIM a separate FX. Fixed recalls the existing reference
level and restores the preceding level on exit. Use Set reference level first.

The legacy control room keeps its existing UI and persistence. EVO state is saved
by REAPER in the project; the legacy external state is not restored over it.
Peak/LUFS meter view is retained. The ILP2 and Pad functionality is unchanged.
Control Room and the template's separate Outputs hierarchy are protected from
surface banking. No bitmap artwork is included in this repository.

Place the following locally beside the extension in `ReaNuage_Assets`:
`MonControl_bkgndB.bmp`, `MonPanelBack.bmp`, `Monitor Knob.bmp`,
`Monitor Dim On.bmp`, `Monitor Mute Off.bmp`, `Monitor Mute On.bmp`,
and the supplied `BUTTON_CS_*.bmp` images. Missing images have drawn fallbacks.

## v0.18.1 detection correction

The standalone monitor window opens in its EVO layout even if detection fails.
The title identifies this build. A Validate tracks button and the action
`ReaVo: Validate EVO Control Room` report missing hierarchy markers and resolved
roles. Discovery reconstructs the actual folder tree using I_FOLDERDEPTH,
supports the template inside an enclosing folder, accepts Outputs nested in
Control Room or as its sibling, and no longer rejects the entire room because
the speaker section is incomplete. Duplicate room roots fail closed.

## v0.18.2 display update

The separate Meter page and tab strip have been removed. The monitor panel
now uses its full native-aspect-ratio client area without a scrollbar or
meter-mode lease. Existing channel and Pad metering is unchanged.
The compact monitor composes into its own reusable offscreen buffer and
invalidates only when the visible level, Dim, Mute, monitor track/project
identity or window dimensions change. Exposed regions use the cached frame.
