# Allmiibo LCD emulator (experimental)

This is a separate local PC development tool, not part of the firmware build
or GitHub Actions. It is intended to execute the actual Cortex-M4 instructions,
not an imitation of the menu. The CPU backend is the separately licensed
GPL-3.0 InfiniEmu project. The firmware image is input data, not linked code.

## Implemented in this first milestone

- Board LCD ST7567: 128x64 monochrome visible pixels, 132 columns, page/column
  commands, display power, inversion, orientation and PBM screenshot output.
- 2 MiB SPI NOR model: JEDEC EF 40 15, WEL, byte read, page program (1 to 0),
  sector erase, sleep/wake and status. Flash timing is not modeled.
- GPIO board mapping from Pixl.js v2.16.0: CS 27, DC 28, RESET 29, flash CS 18,
  active-low buttons 5/6/7. Virtual battery input is provisional.
- Intel HEX converter with checksum and reset-vector checks.
- Standalone peripheral test executable and an experimental InfiniEmu adapter.

## Local build (Linux / WSL)

```sh
# From the Pixl.js repository root:
git clone https://github.com/pipe01/InfiniEmu.git ../InfiniEmu
git -C ../InfiniEmu checkout 3d9eba873ac9ea986bf60fbf07c5ef73b12de886
git -C ../InfiniEmu -c url.https://github.com/.insteadOf=git@github.com: submodule update --init --recursive
git -C ../InfiniEmu apply --check "$(realpath emulator/infiniemu-allmiibo.patch)"
git -C ../InfiniEmu apply "$(realpath emulator/infiniemu-allmiibo.patch)"
cmake -S emulator -B emulator/build -DINFINIEMU_DIR="$(realpath ../InfiniEmu)" -DCMAKE_BUILD_TYPE=Release
cmake --build emulator/build --target allmiibo-emu device_tests -j
ctest --test-dir emulator/build --output-on-failure
python3 emulator/hex_to_bin.py pixljs_all.hex allmiibo.bin
emulator/build/allmiibo-emu allmiibo.bin
```

Enter `run 1000000`, `screen screen.pbm`. To send a button press, use
`button 1 1`, run instructions, `button 1 0`, then run again.
Use `quit` to exit. The screen is saved in PBM (open with an image viewer).

Independent peripheral tests without a CPU checkout:

```sh
cmake -S emulator -B emulator/test-build -DALLMIIBO_CPU=OFF
cmake --build emulator/test-build
ctest --test-dir emulator/test-build --output-on-failure
```

## Current limitations

The patched WASM backend booted LCD firmware from workflow run 46144566189
and the down button changed the Japanese launcher selection in Node. The
native runner has not received the same end-to-end verification. NFCT is
idle-only; the Nordic SoC model is incomplete. UICR data is excluded from
the native raw image. Do not interpret an emulator fault as a
firmware bug until the peripheral implementation is checked. The LCD
orientation and analog battery values need hardware comparison. No BLE/NFC
RF timing, persistent virtual flash, GUI, or cycle-accurate power modeling
is claimed. Do not install firmware based only on these tests.

Keep upstream InfiniEmu changes separate and do not include this host
tool in the Nordic firmware target.
