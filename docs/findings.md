# Findings from testing (RX 6800, LarpCity, 1920x1080 @ 240 Hz)

## Pacing lives in the presenter, not the game

Generation recorded onto the title's graphics command list bunches
behind title work at GPU saturation: generated frames land 17-27 ms
after present against an ~8 ms slot, display median gap sticks at one
refresh quantum, and every multiplier feels like base fps. Generation
owned by the swapchain presenter (dedicated queue, fence-gated waits)
holds its slots and reads as real frame generation. A CPU scheduling
policy cannot fix work that does not fit its slot.

## FSR-FG vs XeFG image quality

Same presenter, same pacing: FSR-FG (warp + inpaint) smears badly on
fast motion — disoccluded road/building pixels have no source, so the
fill stretches neighbours. XeFG (learned interpolation) stays clean in
the same scenes. If generated frames ghost at speed, suspect the
interpolator before the pacer.

## Input latency is simulation-bound

OptiScaler Reflex overlay at speed showed Simulation ~45 ms with
RenderSubmit ~5 ms. At ~25 fps base the sim tick alone eats most of
the budget; a press can wait a full tick before it exists to
interpolate. Frame generation multiplies display rate, not sim rate.
Expect roughly 50-90 ms press-to-visible at 4x-6x on this title.

## Menyoo chain order decides XeFG

Menyoo-as-front `dxgi.dll` with OptiScaler renamed `OptiScaler.dll`
behind it: verified working (XeFG swapchain creates, dispatch reaches
count 3, overlay draws). Menyoo in mods mode or as `version.dll`
behind OptiScaler: XeFG creation fails with `0x80004005` because
Menyoo's factory hooks intercept XeFG's probe swapchain. Front-chain
or nothing.

## Menu-state traps

- FG Input = XeFG is a dead setting: OptiScaler waits for frames the
  game never sends. It must be Upscaler.
- In the main menu OptiScaler warns upscalers don't work in menus and
  the multiplier can read 2X. Normal — judge FG after loading a save.
- HUDfix is an FSR-FG-path feature. On the XeFG path UI composition is
  handled by XeFG itself; the HUDfix checkbox does nothing there.
