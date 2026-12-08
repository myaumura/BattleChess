<p align="center"><img src="resources/icon.png" alt="BattleChess knight icon" width="128"></p>

# BattleChess

Unofficial C++ recompilation of Battle Chess for Macintosh (1991), originally written for Motorola 68k processors. Uses SDL3 on modern macOS and Linux/Unix, with an experimental Windows x64 build. Original game data must be supplied separately.

The C++17 core translates recovered Macintosh move rules, opening-book traversal, evaluation, search, save format, and animation logic. The C++17 host replaces the Macintosh Toolbox with SDL3 and native file dialogs. This is a reverse-engineering project, not a clean-room implementation or an official release.

The native app includes local and computer play, the recovered movement and combat animations, PGN and GIF export, dual boards, and optional Lichess play. See the [feature guide and contributor credit](FEATURES.md) and the [comparison with the 1991 Macintosh release](docs/ROADMAP.md#comparison-with-the-original).

## Screenshots

Captured from the native SDL application using an external game-data pack. These are application captures, not mockups; they depict original game artwork, which is outside the MIT license.

| Perspective board | Flat board |
|---|---|
| ![Native perspective board](resources/perspective.png) | ![Native flat board](resources/flat.png) |

![Pawn combat in the native animation runtime](resources/combat.png)

| Both boards and move list | Black-side perspective |
|---|---|
| ![Both boards side by side with the move list and captures](resources/both-boards.png) | ![Perspective board viewed from Black's side](resources/board-rotated-3d.png) |

| Lichess lobby | Lichess game |
|---|---|
| ![Lichess lobby with running games](resources/lichess-lobby.png) | ![Online game showing clocks and the Lichess menu](resources/lichess-game.png) |

| Bishop idle animation | GIF export |
|---|---|
| ![Bishop playing an idle animation](resources/idle-animation.png) | ![GIF export progress over the board](resources/gif-export-progress.png) |

The Lichess images use simulated Board API events. The [build guide](docs/BUILD.md#refresh-documentation-screenshots) describes how to regenerate the captures.

## Documentation

- [Build on macOS, Linux, and Windows](docs/BUILD.md): dependencies, core/app builds, release builds and troubleshooting.
- [Code style](docs/CODE_STYLE.md): naming, filenames, namespace indentation and formatting commands.
- [Roadmap and validation](docs/ROADMAP.md) covers original-game comparisons and the planned iPadOS and Windows ports.
- [External game data](docs/DATA.md): required pack files and the boundary between source and original resources.
- [BattleChess-re-tools](https://github.com/myaumura/BattleChess-re-tools): the public reverse-engineering tools; [prepare data](https://github.com/myaumura/BattleChess-re-tools/blob/main/docs/PREPARE_DATA.md) and [follow the recovery process](https://github.com/myaumura/BattleChess-re-tools/blob/main/docs/WORKFLOW.md).

## Build the core

Requires a C++17 compiler and CMake 3.20+. No original files, SDL, or Python are needed for the default build.

```sh
./tools/build.sh
```

The script selects a core-only Debug build, compiles it, and runs the core tests, even after an earlier app build. To enable AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
./tools/build.sh -DBC_SANITIZE=ON
```

## Build and run the game

The application additionally requires SDL3 3.4+ development files and an external prepared data pack. Original binaries, disk images, graphics, audio, fonts, and generated resource tables are excluded from this repository. Prepare the pack with [BattleChess-re-tools](https://github.com/myaumura/BattleChess-re-tools/blob/main/docs/PREPARE_DATA.md); see [the data contract](docs/DATA.md) for the required result.

See [Build instructions](docs/BUILD.md) for dependency installation, custom SDL paths, release builds, and troubleshooting. These scripts do not download dependencies or game data.

```sh
export BC_DATA_DIR=/absolute/path/to/prepared-data
./tools/build.sh -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR"
./tools/run.sh
```

Both scripts work from any directory. `run.sh` configures and builds the app before launching it, so changing the data pack also rebuilds its compiled catalogs. All tests in this repository are C++; Python is not required.

For PowerShell and Visual Studio, see the [Windows x64 build steps](docs/BUILD.md#windows-x64).

Direct CMake use on macOS and Linux:

```sh
cmake -S . -B build -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR"
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/battlechess --data "$BC_DATA_DIR"
```

Add `-DCMAKE_PREFIX_PATH=/path/to/sdl3` when SDL is installed outside CMake's search path. Direct CMake commands retain cached options; `tools/build.sh` selects the core by default, and an explicit `-DBC_BUILD_APP=ON` enables the application.

## Controls

Click a piece, then its destination. The menus provide new game, open/save, take back, replay, board setup, move suggestions, and player/view settings. Human White and Mac Black are the initial modes. Promotion presents the recovered piece choices after the pawn moves.

Command/Ctrl+N, O, S, B, R, and Q access the corresponding menu actions. Command/Ctrl+F forces a computer move; Command/Ctrl+M suggests a move. Open menus with a click or by pressing, dragging and releasing. Escape dismisses a menu or selection. `--flat` starts with the flat board, and `--serial DEVICE` connects a serial device on POSIX hosts. `--help` lists application options.

Actions → Export PGN… (Command/Ctrl+E) writes the session's recorded moves. Games started from a custom position include a FEN tag. Actions → Import PGN… (Command/Ctrl+I) loads the first game's main line for Take Back and Replay. Actions → Export GIF… (Command/Ctrl+G) records the current session's move animations from the chosen side.

View → Show Both Boards places the perspective and flat views beside the game record. View → Enter Full Screen toggles full screen, also available via F11.

Debug → Show FPS displays the rate of frames presented by the game window.

View includes toggles for coordinates and captured pieces. **Rotate Board** turns the flat
board to face Black. **Rotate for Player to Move** follows the current player in a local
two-player game or your side in a computer or online game. **Rotate 3D Board Too** also turns
the perspective board, including move and combat animations. The `--rotate-3d` flag enables
this option at startup.

View → Idle Animations opts into recovered bishop fidgets during quiet human turns. The native scheduler uses a separate random stream.

View → Animation Speed opens a submenu with 1x (original timing), 1.25x, 1.5x, 1.75x, and 2x for movement, combat, and capture fades. Hover or click Animation Speed, then release over a speed to select it. The selected speed lasts for the current application session and is independent of the computer's thinking time.

## Lichess

The optional Lichess menu supports casual games, challenges, the Lichess AI, and game analysis. Choose **Connect…** to open the token page, create a token with the requested scopes, and paste it into BattleChess. macOS stores it in Keychain. On other platforms it lasts for the session, or you can set `BC_LICHESS_TOKEN`.

The recovered engine and hints are disabled during online play. The Lichess menu shares the Modem menu slot and is available when no serial device is connected. Build with libcurl for online play. The headless tests use a local fake server and simulated Board API events.

## Layout

```text
config/          Build and formatting configuration
src/main.cpp     Native entry point
src/core/        SDL application loop and integration checks
src/interface/   SDL input dispatch and native file picker
src/drawing/     Scene rendering, launch screen and animation
src/audio/       SDL sound playback
src/actions/     Menu commands and game file operations
src/management/  Computer search and modem workers
src/entity/      Live game session and history
src/object/      Renderer-owned game textures
src/ui/          Dialogs, board setup and reusable controls
src/util/        PGN and GIF codecs
src/game/        Game rules, board state, saves and turn scheduling
  search/        Opening book, position evaluation and move search
src/system/      SDL helpers and serial modem support
resources/       App icon and native-game screenshots
tests/           C++ checks grouped by module
tools/           Build and run scripts
docs/            Architecture, build, style, roadmap and data requirements
```

Functions retain original addresses and recovery explanations where known. Native adapters are identified separately. Decompiler exports, Ghidra projects, recovery scripts, and evidence captures belong to the reverse-engineering workspace.

A successful build or native test does not establish equivalence to the original Macintosh executable.

## License

Project contributions use the [MIT license](LICENSE). The project is unofficial and is not affiliated with or endorsed by the original rights holders. Original game and third-party material are outside that license; see [NOTICE](NOTICE).
