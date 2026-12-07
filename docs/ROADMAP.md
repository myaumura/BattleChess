# Roadmap and feature coverage

The project targets the 1991 Macintosh release of Battle Chess for Motorola 68k processors, with a C++17 engine and an SDL3 host. It is playable with an external prepared data pack. The [feature guide](../FEATURES.md) describes the native extensions and credits their authors.

## Covered features

“Implemented” means the native path exists and has focused checks. It does not mean a complete original-session comparison has passed.

| Area | Current coverage | Validation boundary |
|---|---|---|
| Source repository | Root-level source, configuration, C++ tests, build/run scripts, MIT license and provenance notice; original data and recovery tooling kept separately | Source-only isolation build passes |
| Board and moves | Original board representation, legal move generation, check detection, captures, castling, en passant and four promotion choices | Core checks include initial-position move-tree counts of 20 / 400 / 8,902 |
| Computer player | Recovered opening-book traversal, evaluation, search, Human/Mac selection, move suggestions and Force Move | Native search/coordinator checks pass; original choices and shared RNG/event order still need comparison |
| Thinking time | Recovered fixed-level budgets, custom-minute entry and search-stop handling | Boundary checks and native UI smoke pass |
| Undo and replay | Native position snapshots and replay within the current session | Native checks pass; the original save format does not preserve session history |
| Rendering | Perspective and flat boards, original shape selection, anchors, hit testing, layering and two-bit side recoloring. Native views include dual boards, a move list, coordinates, captures, full screen and 2D/3D rotation. | Headless smoke checks the native views. The original-game comparison covers the initial board scene. |
| Launch screen | Recovered title artwork at native pixel size, visible for at least 1.5 seconds before automatic entry into the game; startup handles close and quit shortcuts | Saved software-render pixels and event handling checked; minimum duration is a native choice, not measured original timing |
| Movement and combat | Recovered movement/combat graphs, turns, knight obstacles, rook transformations, fades, castling/en-passant submoves, promotion order and checkmate capture | 113 native animation scenarios pass; original timing/audio/choreography comparison remains open |
| Animation data | 646 recovered sequences and 6,824 cumulative frames supported by the external pack | Saved pixels and regenerated data were checked; asset recovery does not prove every live call path |
| Menus and dialogs | Macintosh-style menu tracking with click-to-open, recovered alerts/dialog resources, About rendering, player/view settings and button-release handling | Native resource/UI checks pass; complete window, menu, pressed and disabled appearance needs original captures |
| File handling | Open, Save and Save As; recovered 78-byte format; opaque-byte preservation; atomic writes; macOS `Game`/`IPBC` Finder identity | Native format and transfer checks pass; original-application exchange is unverified; interactive OS file pickers need manual coverage |
| Board setup | Piece placement/removal, Clear Board, position validation and acceptance/cancel paths | Core and native setup checks pass |
| Audio | Recovered sound events and effect selection with SDL playback and pitch adjustment | Dummy-audio tests do not verify audible output or original sound timing |
| Modem play | Recovered packets/checksums, retry/session logic, board/move/promotion/chat/quit paths and POSIX serial hosting | Native pseudo-terminal checks pass; original peer and physical modem compatibility are unverified |
| PGN and GIF | PGN import/export supports session history and custom FEN starts. GIF export replays the recovered animations from either side of the perspective view and replaces the destination after a successful encode. | Core format checks and headless SDL smoke cover import and export. |
| Lichess | Optional Board API adapter for casual play, challenges, Lichess AI, analysis, reconnect and clocks. A test-server override uses a separate test token. | Protocol tests, a loopback client test and injected Board API events. Real-account play remains unverified. |
| Idle animations | Twelve recovered bishop scripts / 218 frames. The optional native scheduler plays pose-matched clips during quiet human turns using separate RNG. | The original loader paths examined so far skip the idle block. Indirect access and original runtime behavior remain unverified. |

Original graphics, sound, fonts, resource tables, archives and disk images are not shipped here. The [data contract](DATA.md) describes the external inputs.

## Validation status

| Target | Recorded result | Remaining platform validation |
|---|---|---|
| macOS core | Source-only build and 22/22 CTest checks with ASan/UBSan on 2026-12-07 | Broader compiler and architecture coverage |
| macOS application | 30/30 CTest checks with ASan/UBSan on 2026-12-07, including the loopback client and headless smoke with the external data pack. Actual-host serial checks are retained in the reverse workspace. | Interactive desktop, file-picker, audio and original-runtime checks |
| Linux | Earlier recovery milestone passed 29 tests, X11/Xvfb smoke and 113 animation scenarios on 2026-10-02 with Ubuntu, GCC and SDL3 | Repeat against the current root layout and external-data build; historical test counts include recovery checks now kept separately |
| Other Unix systems | POSIX-oriented source and CMake setup are present | No current execution result recorded |
| iPadOS and Windows | Planned | Native build, packaging and target-device checks |
| Original Macintosh game | A fresh native opening-board capture matched 163,370 visible content pixels of the saved Macintosh frame at 2× on 2026-12-07, excluding the original cursor. | [Original gameplay and interoperability checks](#comparison-with-the-original) |

Original resources and detailed recovery captures/logs remain in the separate reverse-engineering workspace.

## Comparison with the original

| Area | Original on Macintosh | Current port |
|---|---|---|
| Display and input | Macintosh Toolbox window, one board view at a time, press-drag-release menus. | Resizable SDL3 window with full screen, dual views, board aids, board rotation and click-to-open menus. |
| Movement, combat and sound | Original animation sequences and fixed playback speed. The executable contains bishop idle clips. | Recovered sequences and sound effects, selectable 1×–2× playback, and an opt-in native idle scheduler. Original idle playback remains unverified. |
| Opponents | Computer, another person at the same machine, or modem. | Those modes plus optional Lichess play and browser analysis. |
| Saving and review | Original 78-byte position save with controller settings. | Compatible-format reads and writes plus PGN import/export and animated GIF recording. A finished local game stays available for review and export. |
| Platform integration | Macintosh Toolbox rendering, dialogs, file handling and audio. | SDL3 rendering, input and audio, native file dialogs and a user-supplied data pack. |

The saved comparison used the original executable on System 7.0 in Mini vMac. It covers the 511×320 board content, excluding the original cursor rectangle. A New Game dialog capture and menu-tracking observations also survive. The recorded About attempt failed in the emulator, and the recorded first move did not reach a stable completed turn.

1. **Establish a repeatable reference session.** Record the executable version, system image, emulator configuration, starting position and inputs. Complete a human/computer turn and capture its final position. Investigate the original About failure and record the screen states for menus, dialogs and disabled controls.
2. **Compare computer decisions and presentation.** Replay identical positions, settings and moves with the native extensions off. Compare opening book, hints, Force Move and timed search. Capture movement and combat in both directions, castling, en passant, promotion and checkmate. Record move choices, event and RNG order where observable, frame sequences, sound events and duration.
3. **Resolve original idle playback.** Trace possible indirect archive reads, selection and timing gates. Confirm playback in the original runtime if a reachable path is found. The native scheduler has separate timing and selection rules.
4. **Verify save and modem exchange.** Exchange saves in both directions and check position, side to move and controller settings. With an original modem peer, record moves, board setup, promotion, chat, retries and quit. Validate physical dialing and flow control separately.

## Platform milestones

### Linux

Build the core and app from the current checkout, run CTest with the external pack and exercise the desktop in X11 or Wayland. Record the compiler, architecture, SDL version and results for resizing, dialogs, audio and input.

### iPadOS port

- Build the SDL3 host for the iOS SDK with Xcode and validate launch in the simulator and on a physical iPad. Resolve a locally prepared data pack through the app bundle or sandbox. Keep original resources outside repository and release artifacts. [SDL iOS integration](https://wiki.libsdl.org/SDL3/README-ios)
- Verify tap input for moves, menu tracking, promotion and setup. Fit the boards and move list in portrait and landscape, including safe areas. Make cursor loading optional when a pointer is unavailable.
- Use the app's Documents directory or a document picker for saves, PGN and GIF. Verify audio and suspend/resume. Make the POSIX modem and optional Lichess integration explicit build decisions for this target.
- The first milestone is a full local game on iPad with save/reopen, both orientations and working sound. Record simulator and physical-device results separately.

### Windows port

- Build x64 with CMake, MSVC and SDL3. Check SDL entry-point and DLL handling. Run the core tests and launch with an external data pack. [SDL Windows integration](https://wiki.libsdl.org/SDL3/README-windows)
- Port POSIX temporary-file handling used by saves, PGN/GIF export and checks. Preserve atomic destination replacement and exercise paths with spaces and non-ASCII characters. Start with local play and isolate the `termios` modem backend behind the existing host boundary before wiring a Windows serial backend.
- Run CTest and verify a local game, dialogs, sound, high-DPI resizing, full screen and save/reopen on Windows. Validate optional libcurl play and Windows serial support as separate follow-up milestones.

## Online validation

Play a full casual game against another account, exercise the AI and browser analysis flows, and verify reconnect in a game already in progress. Use the [test-server option](BUILD.md#use-a-lichess-test-server) for controlled Board API scenarios before checking the live service.

## Project boundaries

The repository supports user-supplied data; it does not distribute original game/system resources or extraction tooling. The separate reverse workspace retains the broad Ghidra export and its unresolved decompiler failures; completing that export is a different task from validating a native feature.

This is not a clean-room implementation. The [MIT license](../LICENSE) covers project contributions within the scope described in [NOTICE](../NOTICE), and does not grant rights to original or third-party material.
