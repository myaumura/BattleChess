# BattleChess code style

BattleChess combines a C++17 engine with a C++17/SDL3 host. Use the conventions of the layer being changed and keep refactors focused on the affected module.

## Code areas

| Area | Role | Naming approach |
|---|---|---|
| `src/` | Application, SDL rendering and native platform adapters | C++ conventions below for new and refactored modules |
| Recovered modules in `src/game/`, `src/drawing/`, and `src/system/` | Game logic, presentation and modem support | C++ conventions; preserve recovered layouts and numeric identifiers |
| `tests/` | Core checks and native integration checks | Follow the language and module being checked |
| External `BC_DATA_DIR` pack | Generated resource catalogs, fonts and original data | Generator-owned names and formatting; see [the data contract](DATA.md) |

The opening comments on recovered modules identify their provenance and summarize their purpose. Native adapters for recovered formats identify their role in the same comments. Preserve original offsets, recovered labels and provenance comments. Style changes must preserve board representation, resource IDs, error messages, rendering/input order, timing and RNG usage.

## C++ naming

| Element | Style | Examples |
|---|---|---|
| Types, including structs, classes and enums | PascalCase | `GameSession`, `SetupUI`, `ResourceDialogKind` |
| Fields, methods and C++ free functions | lowerCamelCase | `heldPiece`, `restore`, `findResourceDialog` |
| Parameters and local variables | lowerCamelCase | `engineSquare`, `itemIndex` |
| `enum class` entries | lowerCamelCase | `dialog`, `alert`, `localMove` |
| Macros and header guards | SCREAMING_SNAKE_CASE | `BC_SETUP_UI_H`, `BC_RESOURCE_DIALOG_H` |
| C++ constants (`constexpr` and namespace-scope `const`) | kCamelCase | `kMaxBoardPieces`, `kItemTypeMask` |
| Named namespaces and namespace aliases | lowerCamelCase | `fs`; `resourceDialog` if introduced |

Selected declarations from [ResourceDialog.h](../src/ui/components/ResourceDialog.h) and [SetupUI.h](../src/ui/SetupUI.h):

```cpp
enum class ResourceDialogKind : uint8_t {
    dialog = 0,
    alert = 1,
};

struct SetupUI {
    recoveredCore::Position originalPosition{};
    recoveredCore::Position position{};
    uint8_t heldPiece = 0;
    uint8_t heldSide = 0;

    void begin(const recoveredCore::Position &initialPosition);
    void restore();
    const char *done(game::BCGame &game);
};
```

Calls into SDL and platform C APIs retain their interface names, such as `SDL_RenderRect` and `fsetxattr`. Generated fields such as `OriginalDialogItem::resource_id` retain their spelling. Engine interfaces use module namespaces, for example `game::apply` and `setupBoard::validate`.

Preserve recovered record layouts, integer widths, numeric IDs and original labels/file offsets in provenance comments. C++ constants use `kCamelCase`; header guards and macros use `SCREAMING_SNAKE_CASE`.

## Filenames

New C++ headers, implementations and checks use PascalCase: `ResourceDialog.h`, `ResourceDialog.cpp` and `SetupUICheck.cpp`. Keep initialisms uppercase, as in `SDLHelpers.cpp` and `SetupUI.h`. The conventional entry point remains `main.cpp`.

Library modules and their checks follow the same PascalCase convention: `SetupBoard.h`, `SetupBoard.cpp` and `SetupBoardCheck.cpp`. Generated headers such as `original.hpp` retain the filenames required by the external data contract.

When renaming a file, update every include and CMake source path. Their case must match the filename on disk, including on case-sensitive systems.

## Formatting and namespaces

[config/clang-format.yaml](../config/clang-format.yaml) is the formatter configuration. It uses LLVM style with four-space indentation, a 100-column limit and opening braces on the same line. Functions, conditionals and loops use multiline bodies. Include sorting is disabled.

Put each enum case on its own line, with a trailing comma after the last case.

Declare one data member per line in structs and classes, even when consecutive members share a type.

Indent the contents of every namespace, including anonymous namespaces, by four spaces (`NamespaceIndentation: All`). Keep implementation helpers and constants in anonymous namespaces inside `.cpp` files, as in [ResourceDialog.cpp](../src/ui/components/ResourceDialog.cpp) and [SetupUI.cpp](../src/ui/SetupUI.cpp). A named module namespace can group public declarations and definitions; update its callers together when introducing one.

Example from `SetupUI.cpp`:

```cpp
namespace {
    constexpr unsigned kMaxBoardPieces = 32;

    bool isBoardSquare(int square) {
        return square >= 0 && square < 120 && !(square & 0x88);
    }
} // namespace
```

Run from the repository root with `clang-format` installed. If the executable is outside `PATH`, use its full path. Pass the configuration explicitly:

```sh
clang-format --style=file:config/clang-format.yaml -i \
    src/ui/components/ResourceDialog.h src/ui/components/ResourceDialog.cpp
```

To check formatting without changing files:

```sh
clang-format --style=file:config/clang-format.yaml --dry-run --Werror \
    src/ui/components/ResourceDialog.h src/ui/components/ResourceDialog.cpp
```

Format only files involved in the change. Recovered and generated source keeps its separate provenance and generation workflow; see [the data contract](DATA.md).

## Readability and checks

Keep public headers small and group related work into named functions. For example, `drawResourceDialog` coordinates frame, icon and item drawing while private helpers handle text wrapping, pictures and clipping. Preserve the sequence of operations and failure handling when extracting those helpers.

Name C++ check scenarios after the behavior they verify, such as `checkClearPreservesHeldPiece` and `checkDoneRejectsInvalidBoard` in [SetupUICheck.cpp](../tests/ui/SetupUICheck.cpp). Preserve existing assertions and validate changes with [the documented build checks](BUILD.md#checks-and-troubleshooting).
