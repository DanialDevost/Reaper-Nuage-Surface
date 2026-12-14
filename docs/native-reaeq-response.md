# Native ReaEQ response model (experimental)

Static inspection of the supplied 510976-byte x64 ReaEQ DLL identified a filter-design routine near RVA 0x1800. Its constants and arithmetic indicate a bandwidth floor of 0.01 octaves, frequency ceiling 0.49 * sample rate, a capped frequency-dependent bandwidth correction (pi/2 above pi/2 digital frequency), and shelf slope derived from inverse squared bandwidth, clamped to 0.01..1.2. The new graph-only model uses these findings with conventional biquad coefficient formulas. The DLL is not loaded by ReaNuage.

The model is not a bit-exact reconstruction. In particular, alternate extreme-gain branches, actual bandwidth parameter precision, native curve display behavior, global gain, wet/dry and filter response at extreme settings require further validation. Native DSP remains unchanged. Compare single enabled bands against measured impulse responses at multiple sample rates before treating the curves as exact.

The surface retains coefficient/curve caching. Both Lua renderers use the same mathematical model independently; the legacy plug-in model is unchanged.
