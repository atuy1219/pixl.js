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
