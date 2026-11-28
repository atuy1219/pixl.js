# Browser runner (experimental)

Use the pinned InfiniEmu commit and the compatibility patch. No emulator
Actions workflow or generated WASM binaries are committed.

## Windows (PowerShell 7)

From the Pixl.js repository root, with Git, CMake, Ninja, Python and Emscripten
on PATH:

```powershell
git clone https://github.com/pipe01/InfiniEmu.git ../InfiniEmu
git -C ../InfiniEmu checkout 3d9eba873ac9ea986bf60fbf07c5ef73b12de886
git -C ../InfiniEmu -c 'url.https://github.com/.insteadOf=git@github.com:' submodule update --init --recursive
$patch = (Resolve-Path emulator/infiniemu-allmiibo.patch).Path
git -C ../InfiniEmu apply --check $patch
git -C ../InfiniEmu apply $patch
$infini = (Resolve-Path ../InfiniEmu).Path.Replace('\','/')
emcmake cmake -S emulator -B emulator/build-wasm -G Ninja "-DINFINIEMU_DIR=$infini" -DCMAKE_BUILD_TYPE=Release
cmake --build emulator/build-wasm --target infiniemu-wasm --parallel
python -m http.server 8000 --bind 127.0.0.1 --directory emulator/build-wasm/web
```

Apply the patch only once to a clean pinned backend. If you already modified
InfiniEmu, use a separate clean checkout; do not discard local changes.

## Linux

```sh
source /path/to/emsdk/emsdk_env.sh
git clone https://github.com/pipe01/InfiniEmu.git ../InfiniEmu
git -C ../InfiniEmu checkout 3d9eba873ac9ea986bf60fbf07c5ef73b12de886
git -C ../InfiniEmu -c url.https://github.com/.insteadOf=git@github.com: submodule update --init --recursive
git -C ../InfiniEmu apply --check "$(realpath emulator/infiniemu-allmiibo.patch)"
git -C ../InfiniEmu apply "$(realpath emulator/infiniemu-allmiibo.patch)"
emcmake cmake -S emulator -B emulator/build-wasm -G Ninja -DINFINIEMU_DIR="$(realpath ../InfiniEmu)" -DCMAKE_BUILD_TYPE=Release
cmake --build emulator/build-wasm --target infiniemu-wasm --parallel
python3 -m http.server 8000 --bind 127.0.0.1 --directory emulator/build-wasm/web
```

Open http://127.0.0.1:8000 and select the LCD combined `pixljs_all.hex`
or complete 512 KiB binary. Reset creates a fresh Worker and virtual flash.
LCD output is produced by the emulated firmware, not synthetic menu data.

## Regression tests

```sh
node --test emulator/web/image.test.mjs
node emulator/build-wasm/web/smoke.mjs
node emulator/build-wasm/web/smoke.mjs firmware/pixljs_all.hex --buttons
```

The compatibility baseline was verified in Node with Emscripten 7.0.1,
Node 24.22.3 and LCD artifact from run 46144566189 (firmware commit
1184582313be9026b37eebc83254451ba35b5463). SHA256 of combined HEX:
fa093ab82ef69db810f15ac5c48a6ce48d508c2f4e88d0dc30fc799528dce37a.
The original test reached a nonblank LCD frame at 24700000 steps and
the down button changed the LCD. Rebuild and repeat tests after changes.
Raw BIN uses the Pixl.js 2.16.0 UICR defaults. NFCT is idle-only; RF/BLE,
native runner boot and cycle-accurate peripheral timing are not validated.
