# ChowMultiTool

A WCLAP port of [ChowMultiTool](https://github.com/Chowdhury-DSP/ChowMultiTool) by Jatin Chowdhury (GPL-3.0, release v1.1.0). It
is not an official build.

Build: `scripts/build-port.sh ../chow-multitool` in `circuit-forge`. It needs the submodules `modules/chowdsp_utils`,
`modules/chowdsp_wdf` and `modules/eigen`.

## What works

Tried by script in the kit's test page:

- all seven tools: points and bands to drag, menus, linear phase, drawing an equaliser and letting it be fitted
- the waveshaper's curves: free drawing, a formula, points
- undo and redo
- presets: the menu, saving, saving again, deleting, loading from a file and saving to one, copying, also after reopening the editor
- loading a state while a menu or a question is open, reopening the editor
- the same while the host has stopped the audio
- 4536 damaged states: the sound stays finite, and a good state loaded afterwards plays as usual

The editor was compared with pictures that the unchanged original drew natively.

## Sound

The built module was compared with the unchanged original, built natively for arm64 with its own JUCE: 687 renders of all tools,
every parameter at several values and moving, the presets, four sample rates.

- Against the original as it is, 371 are identical to the bit, and some differ audibly. Three things that don't come from the
  port explain it:
  - The "Werner" and "ARP" filters use the processor's estimate of a reciprocal square root, which is another one on each processor
    and up to 30 dB below the signal. The port calculates it exactly.
  - macOS's `sin`, `exp` and `pow` round the last digit differently. The brickwall filters at low cutoffs and the sine after big jumps
    of its frequency make up to -26 and -13 dB out of it.
  - The original uses macOS's Fourier transform.
- With an exact root, JUCE's own Fourier transform and the maths functions of the module in the original, 518 are identical to
  the bit and the others differ by less than -115 dB.
- Moving the bands of the linear phase equaliser is the exception: when a new impulse response is ready depends on the computer, and
  the original doesn't sound the same twice, either.

## What doesn't

- Presets are kept in a folder of the plugin's own. They are only kept between sessions if the host gives the plugin such a
  folder (not tested). The menu items for this folder are left out, "Save Current Preset To File" is new.
- "Load Preset From File" also stores the preset in that folder, where the original only loads it. It asks before it replaces one.
- There are no remote controls, no modulation of parameters by the host and no presets in the host's own browser, which the
  original's CLAP has, no switch for OpenGL, and no log file.
- "View Source Code" opens a new tab. A native host may ignore it.

Not tested: the page in a native host, long sessions.

## What was changed

- `CHOWMULTITOOL_HEADLESS` leaves out the editor: `module.wasm` plays and has no editor, `ui.wasm` holds a second processor that is
  only edited and shown. The curves, which are no parameters, go from there to the module with the state.
- There are no threads: the linear phase equaliser calculates its impulse response on the main thread, the waveshapers' tables are
  filled at once, the analysers run on a timer, and the fit of a drawn equaliser runs in small steps (`shim/Steps.h`).
- `WebPresets.cpp` is the preset menu without dialogs that block.
- The bottom bar's menus open above it, a page has no room below.
- Nine icons are from Font Awesome Free instead of Font Awesome Pro. They have the same shapes.
- Fixed, as the original has them, too:
  - Curves drawn after a preset was chosen were lost when the state was loaded.
  - A waveshaper point at the left or right edge divided by zero.
  - Samples at the right edge of a drawn curve or a formula, or beyond it, read past the end of the curve's table.
  - The sine of the signal generator could get louder with every jump of its frequency, without a limit. It starts again now when
    it is 1.7 times as loud as it should be, or quieter than 0.6 times.
  - A damaged preset or state threw an exception. Now it changes nothing.
- A sample at the input that is no finite number counts as 0, and none is louder than 40 dBFS. In the original such a sample
  silences some tools for good. `reset()`, which the original doesn't have, clears all filters, also after a curve's overflow.
- `CMakeLists.txt` changes a few lines of chowdsp_utils and LBFGS++ in copies, for JUCE 8 and WebAssembly. xsimd uses its SSE4.1
  code, with Emscripten's headers for it.

## Licences in the source tree

The plugin is under GPL-3.0, and JUCE is under AGPL-3.0, so the bundle as a whole is too.

chowdsp_utils reads the numbers of a version, and changes atomic booleans, with functions from answers on Stack Overflow. They aren't
in the bundle: `shim/version_number.h` is written anew from a specification, nothing uses the others, and `CMakeLists.txt` leaves all
of them out of its copies.
