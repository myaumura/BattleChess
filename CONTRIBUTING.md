# Contributing to BattleChess

## Reporting a problem

Open an issue with the commit or release you tested, your OS and architecture, and the steps to reproduce the problem. Include the expected and actual behavior, relevant logs, and the build or launch command. For an original-game discrepancy, identify the Macintosh version and include the exact position or move sequence when possible.

## Preparing a pull request

- Keep changes focused and follow the project's [C++ style](docs/CODE_STYLE.md). Place focused checks alongside the related tests in `tests/`.
- Preserve recovered labels, file offsets, resource IDs, and provenance comments. For changes to recovered behavior, describe the evidence and identify any native behavior introduced by the change.
- Credit adapted work in the pull request and commit history. Follow the [license](LICENSE) and [provenance notice](NOTICE).
- Keep original binaries, disk images, fonts, game media, and generated resource tables out of the repository and issue attachments. Build with your own external data pack. [Data preparation and file requirements](docs/DATA.md)

## Running checks

From the repository root, build and test the core with AddressSanitizer and UndefinedBehaviorSanitizer.

```sh
./tools/build.sh -DBC_SANITIZE=ON
```

For SDL application changes, also run the app checks with `BC_DATA_DIR` set to your prepared pack.

```sh
./tools/build.sh -DBC_BUILD_APP=ON -DBC_DATA_DIR="$BC_DATA_DIR" -DBC_SANITIZE=ON
```

For prerequisites and optional build flags, see the [build guide](docs/BUILD.md). In the pull request, list the checks you ran, their results, and any manual testing you performed. If you compared behavior with the original Macintosh game, include the version, inputs, and observed differences.

See [CONTRIBUTORS.md](CONTRIBUTORS.md) for project credits.
