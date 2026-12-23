# ReaVo v0.14 — Pad startup recovery

This is a focused fix based on v0.13, not a layout or ILP2 revision.

- Frame and child use Unicode Win32 registration, creation, and default dispatch consistently.
- On creation failure, the exact failing stage and Win32 error are recorded in the XynergiPad section of ReaNuage_Windows.ini, key LastStartup. A single automatic retry occurs after the surface starts running, using a centered position.
- Saved geometry is accepted only if a meaningful part of the window and its title bar remain in a connected monitor work area.
- New REAPER action **ReaVo: Show / reset Pad window** (REAVO_SHOW_PAD). It creates or restores the window centered on REAPER's monitor, independent of previous placement. If creation fails the REAPER console reports the stage and error.
- Closing the Pad hides it, rather than losing access. The action restores it.
- The Windows-only test exercises the same registration, window/child creation, visibility, and destruction path twice (including class reuse) and tests offscreen rejection.

The Win32 mismatch and unchecked failure paths were identified by source inspection. The user's exact runtime failure has not been reproduced in REAPER; a Windows smoke test cannot replace the user's real host/surface test.
