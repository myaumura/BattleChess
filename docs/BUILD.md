# Building BattleChess

Run the project commands below from the repository root. `tools/build.sh` and `tools/run.sh` also work when called by absolute path from another directory.

## Requirements

| Build | Requirements |
|---|---|
| Core and core tests | C++17 compiler, CMake 3.20+ |
| Playable application | Core requirements, SDL3 3.4+ development files, prepared external game data, desktop video/audio environment |
| Lichess online play | Optional libcurl development files. Pass `-DBC_LICHESS=OFF` for a build without online play. |

All repository tests are C++; Python is not required for either build. The core builds without SDL or original game files. The application needs the [external data pack](DATA.md); this repository does not extract or download it. Original Macintosh resources, graphics, sound, and fonts remain outside this checkout.

## macOS

Install Apple's Command Line Tools if they are not already installed:

```sh
xcode-select --install
```

With Homebrew installed, install CMake and build the core:

```sh
brew install cmake
./tools/build.sh
```

For the application, also install SDL3:

```sh
brew install sdl3
```

Then follow [Build and run the application](#build-and-run-the-application) below. Use the compiler's normal host architecture; no original Macintosh emulator is required to run the native application.

## Linux

The following package commands use Debian/Ubuntu names. On another distribution, install equivalent compiler and CMake packages.

For the core:

```sh
sudo apt update
sudo apt install build-essential cmake pkg-config
./tools/build.sh
```

For the application, install your distribution's SDL3 development package. On Debian/Ubuntu releases that provide SDL3 3.4+:

```sh
sudo apt install libsdl3-dev
pkg-config --modversion sdl3
pkg-config --atleast-version=3.4.0 sdl3
```

The last command must succeed. Package availability and versions depend on the distribution release. If the available package is older or missing, install SDL3 3.4+ development files separately and use [a custom SDL installation](#custom-sdl-installation). The project does not build SDL itself.

Then follow the application commands below. Interactive play needs a desktop session with a working SDL video backend. A headless test pass does not verify desktop interaction or audible sound.

## Windows x64

Install Visual Studio 2022 Build Tools with **Desktop development with C++** and CMake. For the app, extract the x64-compatible [SDL3 VC development archive](https://github.com/libsdl-org/SDL/releases) (3.4 or newer) and prepare an external data pack. From PowerShell, set the two paths and run:

```powershell
$Data = "C:/Games/Battle Chess Data"
$Sdl = "C:/Libraries/SDL3"
cmake -S . -B build-windows -G "Visual Studio 17 2022" -A x64 -DBC_BUILD_APP=ON -DBC_LICHESS=OFF "-DBC_DATA_DIR=$Data" "-DCMAKE_PREFIX_PATH=$Sdl"
cmake --build build-windows --config Release --parallel
ctest --test-dir build-windows -C Release --output-on-failure
.\build-windows\Release\battlechess.exe --data "$Data"
```

Set `$Sdl` to the SDL package root containing the CMake configuration. For a core-only build, omit `BC_BUILD_APP`, `BC_DATA_DIR`, and the SDL prefix. CMake copies the shared SDL DLL and window icon beside the app. Keep them alongside the executable if you move it.

To launch without arguments, place the matching runtime data in a `data` folder next to `battlechess.exe` and double-click the executable. Use `--data PATH` to select a different location.

The first Windows build targets local and computer play. Serial modem play and its pseudo-terminal test require POSIX. The optional libcurl client still builds when available, but its POSIX loopback test is skipped on Windows.

## Build and run the application

Prepare a matching data pack with [BattleChess-re-tools](https://github.com/myaumura/BattleChess-re-tools/blob/main/docs/PREPARE_DATA.md), then set its absolute directory. A copied original game archive alone is insufficient; [DATA.md](DATA.md) lists the required files.

```sh
export BC_DATA_DIR=/absolute/path/to/prepared-data
./tools/build.sh -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR"
./tools/run.sh
```

`build.sh` configures a Debug build, compiles it, and runs CTest. It selects the core by default; the explicit app option above overrides that default. `run.sh` configures and builds the app before launching, using `BC_DATA_DIR` for both compilation and runtime data. Switching packs rebuilds the matching compiled catalogs.

Application options can be passed to the run script:

```sh
./tools/run.sh --flat
./build/battlechess --data "$BC_DATA_DIR" --help
```

If you relocate the executable, retain the external pack and pass its path with `--data`. Copy `battlechess-icon.png` beside the executable to retain its optional window icon. Some original resource data is compiled into the local application; generated packs and data-dependent executables are outside this source repository's distribution.

## Custom SDL installation

Point CMake at the prefix containing `lib/cmake/SDL3/SDL3Config.cmake`:

```sh
export SDL3_PREFIX=/absolute/path/to/sdl3/install
./tools/build.sh -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR" \
    -DCMAKE_PREFIX_PATH="$SDL3_PREFIX"
./tools/run.sh
```

CMake retains that prefix in the build cache. Use `-DSDL3_DIR=/absolute/path/to/lib/cmake/SDL3` instead if you need to select the package directory directly.

## Direct CMake and release builds

For a separate core build:

```sh
cmake -S . -B build-core -DCMAKE_BUILD_TYPE=Debug -DBC_BUILD_APP=OFF
cmake --build build-core --parallel
ctest --test-dir build-core --output-on-failure
```

For a release application:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release \
    -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR"
cmake --build build-release --parallel
ctest --test-dir build-release --output-on-failure
./build-release/battlechess --data "$BC_DATA_DIR"
```

Direct CMake commands retain cached options. The shell scripts use `build/`; separate directories keep other configurations independent. Assertion-based checks remain enabled in Release builds.

## Checks and troubleshooting

Enable AddressSanitizer and UndefinedBehaviorSanitizer with Clang or GCC:

```sh
./tools/build.sh -DBC_SANITIZE=ON
./tools/build.sh -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR" -DBC_SANITIZE=ON
```

POSIX builds register up to 22 core or 30 app tests. Windows builds register 20 core or 28 app tests. A POSIX build without libcurl or with `BC_LICHESS=OFF` drops the loopback client check. Python-based host/recovery checks are kept in the separate reverse workspace. The app's automated SDL checks use dummy video/audio drivers; CTest sets them automatically. Run those checks with `ctest --test-dir build --output-on-failure` after building the app.

Standalone C++ checks are grouped under `tests/game`, `tests/drawing`, `tests/management`, `tests/ui`, and `tests/util`. [CTest registrations](../tests/targets.cmake)

### Use a Lichess test server

The libcurl build can connect to a Board API-compatible test server instead of the default `https://lichess.org`. Start the server, launch the app with its base URL and a test credential, then choose **Lichess → Connect…**.

```sh
BC_LICHESS_URL=http://127.0.0.1:8080 BC_LICHESS_TEST_TOKEN=test-token ./tools/run.sh
```

The override applies to API requests, event streams and links to games on that server. Use a disposable token accepted by the test server. Test-server connections use `BC_LICHESS_TEST_TOKEN` and leave the normal Lichess token and macOS Keychain entry alone. Unset `BC_LICHESS_URL` to return to the production service. The automated checks use their own loopback server and injected replies.

### Refresh documentation screenshots

Run the app build above with `BC_DATA_DIR` set. `native_smoke` saves PNGs in the build directory using SDL's software renderer. Copy the following captures from that run to `resources/`.

| Capture in `build/` | File in `resources/` |
|---|---|
| `readme-perspective.png` | `perspective.png` |
| `readme-flat.png` | `flat.png` |
| `readme-combat-60.png` | `combat.png` |
| `both-boards-panel.png` | `both-boards.png` |
| `board-rotated-3d.png`, `lichess-lobby.png`, `lichess-game.png`, `idle-animation.png`, `gif-export-progress.png` | Same filenames |

`native_smoke` also writes `build/original-comparison.png` with coordinates and the captured-piece strip off. To compare it with a saved initial frame from the original Macintosh executable, pass both paths to the [recovery tools' frame comparator](https://github.com/myaumura/BattleChess-re-tools/blob/main/tools/recompilation/compare_original_frame.py).

```sh
python3 /path/to/compare_original_frame.py build/original-comparison.png \
    --original /path/to/original-initial.png --exact-viewport
```

### Troubleshooting

- **SDL3 package missing or too old:** install SDL3 3.4+ development files and set its CMake prefix. Check the version selected in CMake's configure output.
- **`BC_DATA_DIR` missing or incomplete:** select a prepared pack containing all files listed in [DATA.md](DATA.md), outside the source repository.
- **Runtime data missing:** the path passed with `--data` must refer to the same pack used at build time, including its `assets/` directory and animation pixels.
- **No video device during interactive play:** use a desktop session with an SDL-supported backend. Automated dummy-driver checks exercise native logic and rendering but do not open an interactive window.

See the [roadmap and validation status](ROADMAP.md#validation-status) for what has actually been tested on each platform. These instructions do not claim a fresh Linux build of the current source.
