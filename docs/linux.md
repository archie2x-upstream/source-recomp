# Linux ARM64

The games also build for Linux ARM64. Tested on a Raspberry Pi 5 with an AMD
graphics card (Debian 13, Mesa). The renderer is OpenGL; there is no Metal and
no Direct3D 9 library. `setup.sh` and the app are for macOS: on Linux, build and
run by hand.

## Build on Linux

```sh
sudo apt install clang llvm pkg-config libsdl2-dev libfreetype-dev \
    libfontconfig-dev libopenal-dev libgl-dev
# tools/lift.py reads LLVM's objdump output, not GNU's:
mkdir -p ~/llvm-objdump && ln -s "$(command -v llvm-objdump)" ~/llvm-objdump/objdump
export PATH=~/llvm-objdump:$PATH

python3 tools/gameprep.py
python3 tools/build_game.py --release
```

`game_root` and `linux_root` in `config/local.json` point to the game's files, as
on macOS. `CC=gcc` builds with GCC, but needs about 1.5 GB of memory per job
(`--jobs 2` on a machine with 8 GB).

## Cross-build from macOS

Set these keys in `config/local.json`. They are used only with
`P2_TARGET_OS=linux`, so the same file still builds the Mac version.

| Key | Environment | Value |
|---|---|---|
| `sysroot` | `P2_SYSROOT` | a Debian ARM64 root with the packages above |
| `cc` | `P2_CC`, `CC` | a Clang with a Linux target (Homebrew's `llvm`) |
| `linker` | `P2_LINKER` | `ld.lld` (Homebrew's `lld`) |

```sh
export P2_TARGET_OS=linux
python3 tools/gameprep.py --out build/game-linux/prep
python3 tools/build_game.py --release --build-dir build/game-linux --out build/portal2-native-linux
```

## Checks

`make CC=clang build/abi-smoke && ./build/abi-smoke`, as CI does on
`ubuntu-24.04-arm`. The font check needs more than ten installed fonts. The
Python tests are for macOS for now.

Host code goes through `runtime/host.h`: one file of functions per host,
`host_darwin.c` and `host_linux.c`.

Steam: [steam.md](steam.md). Without `steam_api_dylib`, the dynamic loader looks
for `libsteam_api.so`.
