# Browser runner (experimental)

Requires an installed Emscripten SDK (emsdk) and the same pinned InfiniEmu
checkout as the native runner. Build locally; no emulator Actions workflow.

```sh
source /path/to/emsdk/emsdk_env.sh
emcmake cmake -S emulator -B emulator/build-wasm -DINFINIEMU_DIR="$(realpath ../InfiniEmu)" -DCMAKE_BUILD_TYPE=Release
cmake --build emulator/build-wasm --target infiniemu-wasm -j
python3 -m http.server 8000 --directory emulator/build-wasm/web
```

Open http://localhost:8000 and choose the combined `pixljs_all.hex` or
a complete 512 KiB binary. Firmware stays in the browser. Reset by selecting
the image again; this creates a fresh Worker and virtual flash.
The display is read from the ST7567 model, not synthesized from menu data.

This is initial integration, not a validated browser boot. NFCT and
SoftDevice limitations of the native runner still apply. The WASM build
and real firmware boot must be tested locally before relying on this tool.

## Local diagnostics

```sh
node --test emulator/web/image.test.mjs
node emulator/build-wasm/web/smoke.mjs
node emulator/build-wasm/web/smoke.mjs /path/to/pixljs_all.hex
```

The first test needs only Node. The second runs real Thumb instructions using
InfiniEmu. The third runs the full HEX and captures boot-screen.pbm after
observing a complete LCD transfer. Verify the screenshot manually. UICR HEX
records are preserved; raw BIN uses Pixl.js 2.16.0 bootloader defaults. NFCT
has an idle register model only: no RF field, no response emulation. SoftDevice
and SPIM timing are still incomplete; faults include the PC. Export raw virtual
flash from the browser for diagnosis. No CI for the emulator has been added.
