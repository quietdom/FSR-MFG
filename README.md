# LarpCity OptiScaler XeFG / XeSS setups (AMD)

Configs and notes for running the Xbox Series build (1.0.2.1) on
LarpCity with OptiScaler frame generation on an AMD card. Everything
here was tested on an RX 6800 / i7-11700K / 32 GB at 1920x1080.

## XeFG up to 6x on AMD

Intel gates XeFG multi-frame generation behind their Arc build. On any
other GPU the provider reports `maxSupportedInterpolations = 1`, so the
OptiScaler menu only ever offers 2x.

OptiScaler's in-memory unlock for `libxess_fg` fixes that — five byte
patches plus a present-thunk pacing fix, fail-closed with rollback,
nothing on disk changes. With it, `InterpolationCount` maps straight
to the multiplier:

| InterpolationCount | Output |
| --- | --- |
| 1 | 2x |
| 2 | 3x |
| 3 | 4x |
| 4 | 5x |
| 5 | 6x |

Keep these in `OptiScaler.ini`:

```ini
FGInput = Upscaler
FGOutput = xefg
UnlockMFG = true
MaxInterpolatedFrames = 5
ExtraPacing = true
```

2x through 6x all hold on the RX 6800 in LarpCity, 6x included, with no
smearing in fast motion. That part is the model, not the pacing: FSR-FG
is classic warp-and-inpaint and smears at speed, XeFG's learned
interpolation doesn't.

Two traps:

- **FG Input must be Upscaler.** Set to XeFG and OptiScaler just waits
  for frames nobody sends. FG looks enabled and does nothing.
- **The menu lies until you load a save.** In the main menu OptiScaler
  warns upscalers don't work in menus and the multiplier can read 2X.
  Both are normal — FG only activates in gameplay. Judge it there.

## Upscaler choice

- **FSR31 (recommended):** sharpest on RDNA2, first-launch proven.
  `Dx12Upscaler = fsr31`
- **XeSS:** works, but noticeably softer on the RX 6800 (no XMX
  cores). `Dx12Upscaler = xess` — configs included below if you want
  to compare yourself.

Quality preset (Native / Ultra Quality / Quality / Balanced /
Performance / Ultra Performance) is set in the game (F10 upscaler mode)
or via OptiScaler's QualityRatio overrides. Native is DLAA-like:
heaviest and sharpest.

## Menyoo DX12 + OptiScaler chain (verified)

Menyoo's menu (Insert to open, arrows + Enter to toggle, F6 waypoint
warp) and XeFG can run together, but chain order decides it:

- `bin\dxgi.dll` = Menyoo (front)
- `bin\OptiScaler.dll` = OptiScaler renamed, loaded side by side
  behind it

That combination is verified: XeFG swapchain creates, dispatch reaches
count 3 (4x), Menyoo overlay draws. The other arrangements fail in
practice — Menyoo in mods mode, or as `version.dll` behind OptiScaler,
breaks XeFG swapchain creation (`D3D12InitFromSwapChainDesc` → `0x80004005`)
because its factory hooks intercept XeFG's probe swapchain.
Front-chain or nothing.

To set it up from a working OptiScaler install: close the game, rename
`bin\dxgi.dll` to `bin\OptiScaler.dll`, copy Menyoo's trainer
`dxgi.dll` in as `bin\dxgi.dll`, keep `menyooStuff\` beside it, and set
`open_key = Insert` in `menyooStuff\menyooConfig.ini` if you want
Insert instead of F7. Undo is the reverse rename.

## Verified configs

- `configs/optiscaler-fsr31-xefg4x.ini` — the first-launch proven combo
- `configs/optiscaler-xess-xefg3x.ini` — XeSS upscaling variant

Merge the keys into your existing `OptiScaler.ini` rather than
replacing the whole file.

## UED/VVC unlocker payload (optional)

The Ultimate/Vintage unlocker's payload (`xinput1_4.dll`) sits in the
game `bin\` next to everything above — separate DLL name, so it does
not interfere with the Menyoo/OptiScaler chain. `scripts/install-ued-payload.ps1`
installs it with backup/undo (hash-checked against the published
bundled payload). Its `larp.exe` patch only applies to recognised
stock builds; custom builds get controller support only. Source:
Qu34tin/VI-Larp-UED-VVC-Unlocker (installer MIT, payload as-is).

## Other ports (experimental)

Same keys should carry to other runners of this game build, but only
LarpCity is verified. Porting recipe, in order:

1. Close the game. Merge the config keys above into the runner exe
   folder's `OptiScaler.ini`.
2. Load a save / enter the world before judging anything — menus
   report the upscaler inactive and can read 2X. Both are normal.
3. Confirm dispatch in the stats overlay (your multiplier, e.g.
   `(XeFG 4x)`), not just a higher fps number.

Per-runtime status: LarpCity verified; the Neo C++ build smoke-tested
(XeFG comes up, XeSS output looks soft on RDNA2 — FSR31 recommended
there too). Darner, MiniXS/MiniVI and CNF/Gimzzy builds are untested
by us; Menyoo supports those runners itself, keep the same
front-chain order and re-check dispatch in gameplay. Full notes and
failure shapes in `docs/porting.md`.

## Latency note

Input latency is simulation-bound. At ~25 fps base the sim tick alone
takes ~45 ms, so a press can feel 50–90 ms even when displayed fps is
4x. Frame generation multiplies the display rate, not the simulation
rate. No setting in here changes that.

OptiScaler and Menyoo DX12 are third-party tools by their respective
authors and are not redistributed here.
