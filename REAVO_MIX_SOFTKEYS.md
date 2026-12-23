# ReaVo v0.16 — Mixing-mode softkeys

ReaVo v0.16 builds on v0.15 without replacing the original Xynergi Pad window, Direct2D renderer or ILP2 displays.

## Installing the factory layouts

Keep the original ZIP files **outside the repository**, in the same local artwork directory as the existing ILP2 assets:

```
REAPER/UserPlugins/
  reaper_csurf_nuage.dll
  ReaNuage_Assets/
    Dream II.zip
    MFX4.zip
    Xynergi.zip
    MFX4Layouts.zip
```

The extension now loads `Xynergi/Factory/MixerMM.txt` directly from `Xynergi.zip` and reads `MFX4Layouts/Mixer2.txt` from `MFX4Layouts.zip`. `MixerMM.txt` provides the labels and action names used for the new key groups. `Mixer2.txt` supplies supplementary physical button descriptions for future state decoding; because its COMPOUND IDs do not necessarily match the Xynergi AppMap IDs, it is **not** blindly joined to MixerMM by number.

Original button backgrounds are loaded from `Xynergi/Factory/Resources/`, and existing original Pad bitmaps continue to load from Dream II and MFX4. No copyright-protected original archive files are committed or shipped with the compiled DLL.

The Pad also works without the two new ZIP files, using fallback labels and existing original artwork. To reload the user-supplied ZIP files, restart REAPER or reset the Pad window. The INI key `[XynergiPad] MixerLayoutStatus` reports the number of original mappings read.

## Mixing-mode keys

The first five upper LCD keys directly select **Path (305), EQ (306), Dynamics (307), Aux (308), Plug-ins (309)**. These names and IDs originate in MixerMM.txt. Press the active mode again to cycle its pages; Shift+press the active mode toggles the alternate parameter bank when available.

The five lower LCD keys initially show **Mix (606), Faders To (607), Solo (410), Mute (411), Param Enable (506)**. Clicking Mix opens the additional mixing commands. Solo and Mute toggle the current REAPER channel; this differs from Dream II's original GoMode submenus, which are not exposed completely by the supplied files. Param Enable opens the existing ReaNuage Automation Panel. Original GUI and control feedback remain on the existing REAPER side.

The **MORE** key opens the Mixing command page; **BACK** returns to the primary keys. The top-right extra key cycles **Pan** and **Pre** as before, or pages among Aux targets within the Faders To view.

The mixing command page shows Mix On, Prime, Preview, Write Trim and Isol. **Preview** triggers ReaNuage's already-implemented native Latch Preview operation. Other keys remain visibly disabled where Dream II has no equivalent implemented in ReaVo. The Automation page includes selected-channel **IN = Write** and **OUT = Read**, consistent with Dictionary.txt, and marks other unsupported commands as inactive. The Routing page exposes Patch, Insert Config, Path Copy, Path Order and Library; Insert Config opens the FX control view, while the other original functions remain disabled.

The **Faders To** menu shows the 12 Aux destinations in three five-key banks. Selecting an Aux moves the touchscreen to that send's controls; it deliberately **does not** reassign physical QCon faders. The Pad explicitly indicates this limitation.

## Fidelity and next phase

MixerMM.txt describes the original physical picture keys. The MFX4 layouts include a `SOFT_KEY_MENU` declaration for ten contextual softkey destinations, but their full runtime contents are produced by Dream II's native menu engine. v0.16 displays supported factory commands in those two five-key rows; it does **not** claim to have fully reproduced every native, condition-driven mixing menu. Unmapped commands are visible but disabled so there are no false controls.

The native C++ test validates parsing of BIND records, MFX4 COMPOUND art metadata, page assignments, Aux limits and enabled/disabled actions. The Windows build and live REAPER behaviour must both pass before the interface can be considered fully validated.
