#include "core/ApplicationInternal.h"
#include "ui/components/MacBitmapFont.h"
#include "drawing/hint_outline.h"
#include "Presentation.h"
#include <cstdlib>
#include <stdexcept>

/* Original: DRAWSQUA, file offset 0xb62e. Outline the selected board square
 * using the original perspective/flat polygon and doubled edge path. */
static void drawSelection(SDL_Renderer *renderer, int square, bool flat, unsigned pen = 0) {
    int displaySquare = presentation::engineToDisplay(square), row = displaySquare / 8,
        column = displaySquare % 8;
    const int *xCoordinates = flat ? flat_hit_x : perspective_hit_x;
    const int *yCoordinates = flat ? flat_hit_y : perspective_hit_y;
    int topLeftX = xCoordinates[row * 9 + column] - 1,
        topRightX = xCoordinates[row * 9 + column + 1],
        bottomLeftX = xCoordinates[(row + 1) * 9 + column] - 1,
        bottomRightX = xCoordinates[(row + 1) * 9 + column + 1];
    int top = 20 + yCoordinates[row], bottom = 21 + yCoordinates[row + 1];
    /* Original: DRAW, file offset 0xbf0e. Keep the original >= tie decisions
     * so diagonal selection borders rasterize on the same pixels. */
    auto line = [&](int x, int y, int endx, int endy) {
        int dx = std::abs(endx - x), dy = std::abs(endy - y), sx = x < endx ? 1 : -1,
            sy = y < endy ? 1 : -1, err = dx - dy;
        for (;;) {
            if (pen)
                setGrayscale(renderer, original_outline_gray(pen, x));
            require(SDL_RenderPoint(renderer, x, y), "Selection");
            if (x == endx && y == endy)
                break;
            int twice = 2 * err;
            if (twice >= -dy) {
                err -= dy;
                x += sx;
            }
            if (twice <= dx) {
                err += dx;
                y += sy;
            }
        }
    };
    setGrayscale(renderer, 255);
    line(topLeftX, top, topRightX, top);
    line(topRightX, top, bottomRightX, bottom);
    line(bottomRightX, bottom, bottomLeftX, bottom);
    line(bottomLeftX, bottom, topLeftX, top);
    line(topLeftX + 1, top + 1, topRightX - 1, top + 1);
    line(topRightX - 1, top + 1, topRightX - 1, top);
    line(topRightX - 1, top, bottomRightX - 1, bottom);
    line(bottomRightX - 1, bottom, bottomRightX - 1, bottom - 1);
    line(bottomRightX - 1, bottom - 1, bottomLeftX + 1, bottom - 1);
    line(bottomLeftX + 1, bottom - 1, bottomLeftX + 1, bottom);
    line(bottomLeftX + 1, bottom, topLeftX + 1, top);
}

void Application::renderBoard() {
    setGrayscale(rendererPtr, 255);
    require(SDL_RenderClear(rendererPtr), "Clear");
    SDL_FRect src{0, 0, 512, 330}, dst{0, 20, 512, 330};
    require(SDL_RenderTexture(rendererPtr,
                              ui.flat ? textures.flatBoard.get() : textures.perspective.get(), &src,
                              &dst),
            "Board");
    if (gameState.session.selected >= 0)
        drawSelection(rendererPtr, gameState.session.selected, ui.flat);
    /* Original PRINTHIN (0x66d0): source-first, twenty two-tick phases;
     * destination retains the previous pen until its next scheduled draw. */
    if (gameState.hint) {
        Uint64 ticks = (SDL_GetTicks() - gameState.hintStarted) * 60 / 1000;
        auto pens = original_hint_pens(uint32_t(ticks));
        if (!pens.from)
            gameState.hint.reset();
        else {
            drawSelection(rendererPtr, gameState.hint->from, ui.flat, pens.from);
            if (pens.to)
                drawSelection(rendererPtr, gameState.hint->to, ui.flat, pens.to);
        }
    }
    bool originalScene = animation.busy() || gameState.session.promotionWalk ||
                         gameState.session.mateAnimationDone ||
                         animation.displays(gameState.session.game.position, ui.flat);
    if (originalScene)
        animation.draw(false);
    const recoveredCore::Position &shown =
        ui.editing ? ui.setup.position : gameState.session.game.position;
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&shown, display);
    // PLACE / INSERTFO: back ranks first, equal-y sprites newest first.
    if (!originalScene)
        for (int row = 0; row < 8; ++row)
            for (int col = 7; col >= 0; --col) {
                int i = row * 8 + col;
                if (!display[i])
                    continue;
                int shape = (ui.flat ? flat_shapes : perspective_shapes)[display[i] & 63] - 17;
                int count =
                    ui.flat ? int(std::size(flat_piece_shapes)) : int(std::size(standing_shapes));
                if (shape < 0 || shape >= count)
                    throw std::runtime_error("Invalid original shape selector");
                auto s = (ui.flat ? flat_piece_shapes : standing_shapes)[shape];
                int side = shown.board[presentation::displayToEngine(i)].side;
                auto &t = (ui.flat ? textures.flatPieces : textures.standing)[side * count + shape];
                drawTexture(rendererPtr, t.get(), (ui.flat ? flat_x : perspective_x)[i] - s.hx,
                            20 + (ui.flat ? flat_y : perspective_y)[row] - s.hy, s.width, s.height);
            }
    if (ui.editing)
        for (int side = 0; side < 2; ++side)
            for (int piece = 1; piece <= 6; ++piece) {
                recoveredCore::Position sample{};
                recoveredCore::insertPiece(&sample, piece, side, 0);
                uint8_t codes[64];
                recoveredCore::setupDisplayBoard(&sample, codes);
                int shape = flat_shapes[codes[56] & 63] - 17;
                auto g = flat_piece_shapes[shape];
                drawTexture(rendererPtr, textures.flatPieces[side * 6 + shape].get(),
                            (side == 1 ? 30 : 474) - g.hx, 20 + 30 + (piece - 1) * 40 - g.hy,
                            g.width, g.height);
            }
    if (ui.editing && ui.setup.heldPiece) {
        recoveredCore::Position sample{};
        recoveredCore::insertPiece(&sample, ui.setup.heldPiece, ui.setup.heldSide, 0);
        uint8_t codes[64];
        recoveredCore::setupDisplayBoard(&sample, codes);
        int shape = flat_shapes[codes[56] & 63] - 17;
        auto g = flat_piece_shapes[shape];
        drawTexture(rendererPtr, textures.flatPieces[ui.setup.heldSide * 6 + shape].get(),
                    ui.mouseX - g.hx, ui.mouseY - g.hy, g.width, g.height);
    }
}

void Application::renderMenus() {
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, 0, 0, logicalWidth, 20);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, 0, 19, logicalWidth, 1);
    // Native MenuSelect highlight adapter (original call 0x103f6).
    for (int i = 0; i < 7; ++i)
        if (ui.editing ? i == 5 : i != 5 && (i != 6 || modem.connected())) {
            if (i == ui.menu) {
                setGrayscale(rendererPtr, 0);
                drawRectangle(rendererPtr, ui.menuX[i], 0, ui.menuWidth[i], 19);
            }
            setGrayscale(rendererPtr, i == ui.menu ? 255 : 0);
            drawSystemText(rendererPtr, ui.menuX[i], chicago_available ? 1 : 6,
                           menuResource(i).title);
        }
    if (ui.menu >= 0) {
        auto &m = menuResource(ui.menu);
        setGrayscale(rendererPtr, 255);
        drawRectangle(rendererPtr, ui.menuX[ui.menu], 20, 250, m.count * 18 + 4);
        setGrayscale(rendererPtr, 0);
        drawRectangle(rendererPtr, ui.menuX[ui.menu], 20, 250, m.count * 18 + 4, false);
        for (int i = 0; i < m.count; ++i) {
            bool selected = i == ui.menuItem && menuItemEnabled(ui.menu, i);
            if (selected) {
                setGrayscale(rendererPtr, 0);
                drawRectangle(rendererPtr, ui.menuX[ui.menu] + 1, 22 + i * 18, 248, 18);
            }
            setGrayscale(rendererPtr, selected ? 255 : menuItemEnabled(ui.menu, i) ? 0 : 150);
            const char *label = m.items[i].label;
            if (std::string(label) == "-") {
                drawRectangle(rendererPtr, ui.menuX[ui.menu] + 3, 34 + i * 18, 244, 1);
                continue;
            }
            if (ui.menu == 2 && i == 0)
                label = animation.soundEnabled ? "Turn Sound Off" : "Turn Sound On";
            if (ui.menu == 2 && i == 1)
                label = ui.flat ? "Switch to 3D Board" : "Switch to 2D Board";
            if ((ui.menu == 2 && (i == 2 + gameState.settings.whitePlayer ||
                                  i == 5 + gameState.settings.blackPlayer)) ||
                (ui.menu == 3 && i == gameState.settings.level) ||
                (ui.menu == 6 && i == 2 && gameState.autoAnswer))
                drawSystemText(rendererPtr, ui.menuX[ui.menu] + 4,
                               (chicago_available ? 22 : 26) + i * 18, "+");
            drawSystemText(rendererPtr, ui.menuX[ui.menu] + 16,
                           (chicago_available ? 22 : 26) + i * 18, label);
            if (ui.menu == 2 && i == kAnimationSpeedItem)
                drawSystemText(rendererPtr, ui.menuX[ui.menu] + 234,
                               (chicago_available ? 22 : 26) + i * 18, ">");
            if (m.items[i].shortcut) {
                char key[] = {char(m.items[i].shortcut), 0};
                drawSystemText(rendererPtr, ui.menuX[ui.menu] + 234,
                               (chicago_available ? 22 : 26) + i * 18, key);
            }
        }
        if (ui.menu == 2 && ui.menuItem == kAnimationSpeedItem &&
            menuItemEnabled(2, kAnimationSpeedItem)) {
            auto bounds = speedMenuBounds();
            setGrayscale(rendererPtr, 255);
            drawRectangle(rendererPtr, bounds.x, bounds.y, bounds.w, bounds.h);
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, bounds.x, bounds.y, bounds.w, bounds.h, false);
            constexpr const char *labels[] = {"1x", "1.25x", "1.5x", "1.75x", "2x"};
            for (int i = 0; i < 5; ++i) {
                int y = bounds.y + 2 + i * 18;
                bool selected = ui.speedMenuItem == i;
                if (selected) {
                    setGrayscale(rendererPtr, 0);
                    drawRectangle(rendererPtr, bounds.x + 1, y, bounds.w - 2, 18);
                }
                setGrayscale(rendererPtr, selected ? 255 : 0);
                int textY = y + (chicago_available ? 0 : 4);
                if (animation.speed == 1 + i * 0.25)
                    drawSystemText(rendererPtr, bounds.x + 4, textY, "+");
                drawSystemText(rendererPtr, bounds.x + 16, textY, labels[i]);
            }
        }
    }
}

/* Native resource adapter; no original entry point. Resolve PICT 400..403 for
 * the PAWNSELE dialog (original file offset 0x3d1c). */
static SDL_Texture *promotionPicture(void *context, int id) {
    auto &pictures = *static_cast<std::vector<Texture> *>(context);
    return id >= 400 && id <= 403 ? pictures[id - 400].get() : nullptr;
}

void Application::renderDialogs() {
    if (!gameState.session.promotion.empty() && !animation.busy() && !gameState.session.pending) {
        require(drawResourceDialog(rendererPtr,
                                   *findResourceDialog(408, ResourceDialogKind::dialog), nullptr,
                                   promotionPicture, &textures.promote),
                "Promotion dialog");
    }
    if (ui.textDialog.open) {
        const auto &dialog =
            *findResourceDialog(ui.textDialog.resourceId, ResourceDialogKind::dialog);
        require(drawResourceDialog(rendererPtr, dialog), "Time dialog");
        const auto &field =
            original_dialog_items[dialog.first + (ui.textDialog.resourceId == 404 ? 3 : 1)];
        int x = dialog.left + field.left + 4;
        int y = dialog.top + field.top + (chicago_available ? 1 : 4);
        setGrayscale(rendererPtr, 0);
        drawSystemText(rendererPtr, x, y, ui.textDialog.text.c_str());
        size_t first = std::min(ui.textDialog.cursor, ui.textDialog.anchor);
        size_t count = std::max(ui.textDialog.cursor, ui.textDialog.anchor) - first;
        const int prefixWidth =
            systemTextWidth(std::string_view(ui.textDialog.text).substr(0, first));
        const int textHeight = chicago_available ? chicago_ascent + chicago_descent : 8;
        if (count) {
            const int selectedWidth =
                systemTextWidth(std::string_view(ui.textDialog.text).substr(first, count));
            drawRectangle(rendererPtr, x + prefixWidth, y, selectedWidth, textHeight);
            setGrayscale(rendererPtr, 255);
            drawSystemText(rendererPtr, x + prefixWidth, y,
                           ui.textDialog.text.substr(first, count).c_str());
        } else {
            drawRectangle(rendererPtr, x + prefixWidth, y, 1, textHeight);
        }
    }
    if (ui.alertId) {
        const char *params[] = {ui.message.c_str(), "", "", ""};
        require(drawResourceDialog(rendererPtr,
                                   *findResourceDialog(ui.alertId, ResourceDialogKind::alert),
                                   params),
                "Alert dialog");
    }
}

void Application::captureScreenshot() {
    if (!options.screenshotPath.empty() && (rendered == 0 || (options.smoke && rendered >= 2))) {
        Surface s(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(s), "Screenshot");
        auto output = rendered == 0 ? options.screenshotPath
                                    : options.screenshotPath.parent_path() /
                                          (options.screenshotPath.stem().string() + "-" +
                                           std::to_string(rendered) + ".png");
        require(SDL_SavePNG(s.get(), output.string().c_str()), "Save screenshot");
    }
}

void Application::render() {
    // GETCOMMA 0x2744 / CHANGECU 0x10cd6: System CURS4 while input is blocked,
    // CURS400 during search, CURS401 in check. Native dialogs retain the arrow.
    SDL_Cursor *cursor = SDL_GetDefaultCursor();
    if (ui.mouseX >= 0 && ui.mouseX < logicalWidth && ui.mouseY >= 20 &&
        ui.mouseY < 20 + original_content_height && ui.menu < 0 && !ui.alertId &&
        !ui.textDialog.open && !ui.fileWaiting && !ui.editing &&
        gameState.session.promotion.empty()) {
        if (computer.busy())
            cursor = thinkingCursor.get();
        else if (animation.busy() || gameState.session.pending || modem.busy() ||
                 playerForSide(gameState.settings, gameState.session.game.position.side) == 2)
            cursor = blockedCursor.get();
        else if (game::inCheck(&gameState.session.game))
            cursor = checkedCursor.get();
    }
    if (SDL_GetCursor() != cursor)
        require(SDL_SetCursor(cursor), "Set cursor");
    renderBoard();
    renderMenus();
    renderDialogs();
    captureScreenshot();
    require(SDL_RenderPresent(rendererPtr), "Present");
}
