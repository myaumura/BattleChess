#include "core/ApplicationInternal.h"
#include "ui/components/MacBitmapFont.h"
#include <algorithm>

namespace {
    constexpr int kLobbyWidth = 480, kLobbyHeight = 276, kLobbyRows = 7, kRowHeight = 18;
    constexpr Uint64 kDoubleClick = 400;
} // namespace

std::vector<Application::LobbyRow> Application::lobbyRows() const {
    std::vector<LobbyRow> rows;
    for (size_t i = 0; i < lichess.lobby.challenges.size(); ++i)
        rows.push_back({true, i});
    for (size_t i = 0; i < lichess.lobby.games.size(); ++i)
        rows.push_back({false, i});
    return rows;
}

std::string Application::lobbyRowText(const LobbyRow &row) const {
    if (row.challenge) {
        const auto &c = lichess.lobby.challenges[row.index];
        return "Challenge from " + c.challenger + ": " + c.timeControl +
               (c.rated ? " rated" : " casual");
    }
    const auto &g = lichess.lobby.games[row.index];
    std::string text = (lichess.game.active && g.id == lichess.game.id ? "> " : "") + g.opponent +
                       " - " + g.speed + " - " + (g.myTurn ? "your move" : "their move");
    if (g.secondsLeft >= 0 && g.speed != "correspondence")
        text += " - " + formatLichessClock(g.secondsLeft * 1000);
    if (!g.boardPlayable)
        text += lichess.connection.usesTestServer() ? " - on test server" : " - on lichess.org";
    return text;
}

SDL_Rect Application::lobbyBox() const {
    return {(boardLayout.viewWidth() - kLobbyWidth) / 2,
            20 + (original_content_height - kLobbyHeight) / 2, kLobbyWidth, kLobbyHeight};
}

SDL_Rect Application::lobbyButtonRect(int button) const {
    SDL_Rect box = lobbyBox();
    const int upper = box.y + 192, lower = box.y + box.h - 34;
    switch (button) {
    case kLobbyOpen:
        return {box.x + box.w - 14 - 90, upper, 90, 20};
    case kLobbyDecline:
        return {box.x + box.w - 14 - 90 - 12 - 80, upper, 80, 20};
    case kLobbyTime:
        return {box.x + 14, upper, 170, 20};
    case kLobbyPlayAi:
        return {box.x + 14, lower, 80, 20};
    case kLobbyChallenge:
        return {box.x + 14 + 92, lower, 100, 20};
    case kLobbySeek:
        return {box.x + 14 + 204, lower, 110, 20};
    default:
        return {box.x + box.w - 14 - 70, lower, 70, 20};
    }
}

const char *Application::lobbyButtonLabel(int button) const {
    static std::string labels[kLobbyButtonCount];
    std::string &label = labels[button];
    auto rows = lobbyRows();
    const LobbyRow *row =
        lichess.lobby.selection >= 0 && size_t(lichess.lobby.selection) < rows.size()
            ? &rows[size_t(lichess.lobby.selection)]
            : nullptr;
    switch (button) {
    case kLobbyOpen:
        label = row && row->challenge                                   ? "Accept"
                : row && !lichess.lobby.games[row->index].boardPlayable ? "In Browser"
                                                                        : "Open";
        break;
    case kLobbyDecline:
        label = "Decline";
        break;
    case kLobbyTime:
        label = std::string("Time: ") + lichessTimeControls()[lichess.lobby.timeControl].label;
        break;
    case kLobbyPlayAi:
        label = "Play AI";
        break;
    case kLobbyChallenge:
        label = lichess.lobby.challenging ? "Cancel Ch." : "Challenge...";
        break;
    case kLobbySeek:
        label = lichess.lobby.seeking ? "Cancel Search" : "Find Opponent";
        break;
    default:
        label = "Close";
    }
    return label.c_str();
}

bool Application::lobbyButtonEnabled(int button) const {
    auto rows = lobbyRows();
    bool selected = lichess.lobby.selection >= 0 && size_t(lichess.lobby.selection) < rows.size();
    switch (button) {
    case kLobbyOpen:
        return selected;
    case kLobbyDecline:
        return selected && rows[size_t(lichess.lobby.selection)].challenge;
    case kLobbyTime:
        return lichessItemEnabled(kLichessTime);
    case kLobbyPlayAi:
        return lichessItemEnabled(kLichessPlayAi);
    case kLobbyChallenge:
        return lichessItemEnabled(kLichessChallenge);
    case kLobbySeek:
        return lichessItemEnabled(kLichessSeek);
    default:
        return true;
    }
}

void Application::openLichessLobby() {
    if (!lichess.lobby.open) {
        lichess.lobby.open = true;
        lichess.lobby.selection = 0;
        lichess.lobby.status.clear();
    }
    lichess.connection.request("playing", "GET", "/api/account/playing?nb=50");
}

void Application::renderLichessLobby() {
    SDL_Rect box = lobbyBox();
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x, box.y, box.w, box.h);
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, box.x + 1, box.y + 1, box.w - 2, box.h - 2);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x + 3, box.y + 3, box.w - 6, box.h - 6, false);
    drawRectangle(rendererPtr, box.x + 4, box.y + 4, box.w - 8, box.h - 8, false);
    const int offset = chicago_available ? 0 : 4;
    std::string title =
        "Lichess games" +
        (lichess.connection.username.empty() ? std::string() : " - " + lichess.connection.username);
    drawSystemText(rendererPtr, box.x + 14, box.y + 10 + offset, title.c_str());

    // The list: challenges first, then games (most urgent first, as Lichess sends them).
    SDL_Rect list{box.x + 14, box.y + 32, box.w - 28, kLobbyRows * kRowHeight + 4};
    drawRectangle(rendererPtr, list.x, list.y, list.w, list.h, false);
    auto rows = lobbyRows();
    if (rows.empty())
        drawSystemText(rendererPtr, list.x + 6, list.y + 2 + offset,
                       "No games in progress. Start one below.");
    int first = std::max(0, lichess.lobby.selection - (kLobbyRows - 1));
    for (int i = first; i < int(rows.size()) && i < first + kLobbyRows; ++i) {
        int y = list.y + 2 + (i - first) * kRowHeight;
        bool selected = i == lichess.lobby.selection;
        if (selected) {
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, list.x + 2, y, list.w - 4, kRowHeight);
        }
        setGrayscale(rendererPtr, selected ? 255 : 0);
        std::string text = lobbyRowText(rows[size_t(i)]);
        while (!text.empty() && systemTextWidth(text) > list.w - 12)
            text.pop_back();
        drawSystemText(rendererPtr, list.x + 6, y + offset, text.c_str());
    }
    setGrayscale(rendererPtr, 0);
    std::string status =
        !lichess.lobby.status.empty() ? lichess.lobby.status
        : lichess.lobby.seeking       ? "Searching for an opponent..."
        : lichess.lobby.challenging   ? "Waiting for your challenge to be answered..."
        : lichess.game.active         ? "Leave or finish the current game to start another."
                                      : "";
    drawSystemText(rendererPtr, box.x + 14, box.y + 170 + offset, status.c_str());

    for (int button = 0; button < kLobbyButtonCount; ++button) {
        SDL_Rect r = lobbyButtonRect(button);
        bool enabled = lobbyButtonEnabled(button);
        bool pressed = lichess.lobby.pressed == button;
        setGrayscale(rendererPtr, 0);
        if (pressed)
            drawRectangle(rendererPtr, r.x, r.y, r.w, r.h);
        else
            drawRectangle(rendererPtr, r.x, r.y, r.w, r.h, false);
        if (button == kLobbyOpen && enabled)
            drawRectangle(rendererPtr, r.x - 3, r.y - 3, r.w + 6, r.h + 6, false);
        const char *label = lobbyButtonLabel(button);
        setGrayscale(rendererPtr, pressed ? 255 : enabled ? 0 : 150);
        drawSystemText(rendererPtr, r.x + (r.w - systemTextWidth(label)) / 2, r.y + 2 + offset,
                       label);
    }
}

void Application::lichessLobbyPress(int x, int y) {
    auto inside = [](SDL_Rect r, int px, int py) {
        return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
    };
    SDL_Rect box = lobbyBox();
    SDL_Rect list{box.x + 14, box.y + 32, box.w - 28, kLobbyRows * kRowHeight + 4};
    if (inside(list, x, y)) {
        auto rows = lobbyRows();
        int first = std::max(0, lichess.lobby.selection - (kLobbyRows - 1));
        int row = first + (y - list.y - 2) / kRowHeight;
        if (row < 0 || row >= int(rows.size()))
            return;
        Uint64 now = SDL_GetTicks();
        bool twice = row == lichess.lobby.clickRow && now - lichess.lobby.clickAt < kDoubleClick;
        lichess.lobby.selection = row;
        lichess.lobby.clickRow = row;
        lichess.lobby.clickAt = now;
        if (twice) {
            lichess.lobby.clickRow = -1;
            lichessLobbyAction(kLobbyOpen);
        }
        return;
    }
    for (int button = 0; button < kLobbyButtonCount; ++button)
        if (inside(lobbyButtonRect(button), x, y) && lobbyButtonEnabled(button))
            lichess.lobby.pressed = button;
}

void Application::lichessLobbyRelease(int x, int y) {
    int button = lichess.lobby.pressed;
    lichess.lobby.pressed = -1;
    SDL_Rect r = button >= 0 ? lobbyButtonRect(button) : SDL_Rect{};
    if (button >= 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
        lichessLobbyAction(button);
}

void Application::lichessLobbyKey(SDL_Keycode key) {
    int count = int(lobbyRows().size());
    if (key == SDLK_UP && lichess.lobby.selection > 0)
        --lichess.lobby.selection;
    else if (key == SDLK_DOWN && lichess.lobby.selection + 1 < count)
        ++lichess.lobby.selection;
    else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        lichessLobbyAction(kLobbyOpen);
    else if (key == SDLK_ESCAPE)
        lichessLobbyAction(kLobbyClose);
}

void Application::lichessLobbyAction(int button) {
    if (!lobbyButtonEnabled(button))
        return;
    auto rows = lobbyRows();
    const bool selected =
        lichess.lobby.selection >= 0 && size_t(lichess.lobby.selection) < rows.size();
    switch (button) {
    case kLobbyOpen: {
        if (!selected)
            return;
        LobbyRow row = rows[size_t(lichess.lobby.selection)];
        if (row.challenge) {
            std::string id = lichess.lobby.challenges[row.index].id;
            lichess.lobby.challenges.erase(lichess.lobby.challenges.begin() + long(row.index));
            lichess.lobby.expectingGame = true;
            lichess.lobby.status = "Starting the game...";
            lichess.connection.request("accept", "POST", "/api/challenge/" + id + "/accept");
            return;
        }
        LichessLobby::Game game = lichess.lobby.games[row.index];
        if (!game.boardPlayable) {
            lichess.connection.openUrl(std::string(lichess.connection.baseUrl()) + "/" + game.id);
            return;
        }
        if (lichess.game.active && game.id == lichess.game.id) {
            lichess.lobby.open = false;
            return;
        }
        if (lichess.game.active) {
            // Switching games: stop following the current one quietly.
            lichess.closeGameStream();
            finishLichessAnimation();
            lichess.game.active = false;
        }
        lichessJoinGame(game.id, game.color, game.opponent);
        return;
    }
    case kLobbyDecline: {
        LobbyRow row = rows[size_t(lichess.lobby.selection)];
        std::string id = lichess.lobby.challenges[row.index].id;
        lichess.lobby.challenges.erase(lichess.lobby.challenges.begin() + long(row.index));
        lichess.lobby.selection =
            std::max(0, std::min(lichess.lobby.selection, int(rows.size()) - 2));
        lichess.connection.request("decline", "POST", "/api/challenge/" + id + "/decline",
                                   "reason=generic");
        return;
    }
    case kLobbyTime:
        lichessMenuAction(kLichessTime);
        return;
    case kLobbyPlayAi:
        lichess.lobby.status = "Starting a game against the Lichess AI...";
        lichessMenuAction(kLichessPlayAi);
        return;
    case kLobbyChallenge:
        lichessMenuAction(kLichessChallenge);
        return;
    case kLobbySeek:
        lichessMenuAction(kLichessSeek);
        return;
    default:
        lichess.lobby.open = false;
        lichess.lobby.status.clear();
        return;
    }
}
