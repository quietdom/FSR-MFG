# Other ports (experimental)

The configs in `configs/` were verified on LarpCity (Xbox Series
profiles) on an RX 6800. The same OptiScaler keys should carry over
to other DX12 runners of the same game build, but only LarpCity is
verified. Everything below is experimental until you confirm FG
dispatch in gameplay (`Interpolation count changed` in the log, or
the stats overlay showing your multiplier).

## Generic recipe

1. Close the game. Put these keys in the runner exe folder's
   `OptiScaler.ini` (merge, don't replace the whole file):
   `FGInput = Upscaler`, `FGOutput = xefg`, `UnlockMFG = true`,
   `MaxInterpolatedFrames = 5`, `InterpolationCount = 3` (4x), plus
   your choice of `Dx12Upscaler = fsr31` or `xess`.
2. Load a save / enter the world before judging anything. In menus
   OptiScaler reports the upscaler inactive and the multiplier can
   read 2X — both normal.
3. Confirm in the stats overlay (Page Up) that the small fps reads
   your multiplier (e.g. `(XeFG 4x)`), not just a higher large fps.

## Per-runtime notes

- **LarpCity:** verified (this repo's configs).
- **LarpCity Neo (C++ build):** tested with the same setup — XeFG
  comes up and generates; XeSS output looks soft on RDNA2, FSR31
  recommended there too.
- **Darner / MiniXS / MiniVI / CNF & Gimzzy Larp:** untested by us.
  Menyoo supports these runners and its own OptiScaler chaining
  notes apply; keep the same front-chain order (Menyoo `dxgi.dll`
  in front, OptiScaler as `OptiScaler.dll` behind it) and re-check
  dispatch in gameplay.
- **Native/other DX12 exes:** OptiScaler itself is generic, but the
  XeFG unlock assumes `libxess_fg` runs on your adapter. If
  `Max supported interpolations` stays 1 in the log, the unlock did
  not apply on that build — check `UnlockMFG` landed and that no
  other `dxgi.dll` proxy is intercepting factory creation.

## Known failure shapes

- `D3D12InitFromSwapChainDesc` → `0x80004005` at startup: another
  DXGI hook is intercepting swapchain creation (Menyoo in mods or
  `version.dll` mode behind OptiScaler does this). Use the
  front-chain order from the README.
- FG "enabled" but displayed fps equals base fps: FG Input is set to
  XeFG instead of Upscaler, or you are still in a menu.
