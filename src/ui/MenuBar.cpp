#include "ui/MenuBar.h"
#include "system/SDLHelpers.h"
#include "ui/components/MacBitmapFont.h"
#include "original.hpp"
#include <algorithm>
#include <iterator>
#include <utility>

namespace {
    constexpr int kMenuWidth = 250;
    constexpr int kHeadingX[] = {30, 70, 110, 178, 8, 30, 324, 264, 324, 224};
    // Keep room for both Lichess clocks on the single-board canvas.
    constexpr int kHeadingWidth[] = {40, 40, 68, 46, 18, 160, 60, 60, 60, 40};
} // namespace

MenuBar::MenuBar(Entries entries) : entries(std::move(entries)) {
}

int MenuBar::headingX(int index) {
    return kHeadingX[index];
}

int MenuBar::headingWidth(int index) {
    return kHeadingWidth[index];
}

int MenuBar::popupLeft(int index, int width) {
    return std::min(headingX(index), width - kMenuWidth);
}

/* Native MenuSelect adapter (original call 0x103f6): hit-test visible headings. */
int MenuBar::headingAt(int x, int y) const {
    if (y < 0 || y >= 20)
        return -1;
    for (int i = 0; i < int(std::size(kHeadingX)); ++i) {
        const int left = headingX(i);
        if (entries.visible(i) && x >= left && x < left + headingWidth(i))
            return i;
    }
    return -1;
}

SDL_Rect MenuBar::speedMenuBounds(int width) {
    constexpr int popupWidth = 128;
    const int left = popupLeft(kViewMenu, width);
    const int right = left + kMenuWidth - 1;
    return {right + popupWidth <= width ? right : left - popupWidth + 1,
            22 + kAnimationSpeedItem * 18, popupWidth, 5 * 18 + 4};
}

void MenuBar::open(int menu, int item) {
    selected = {menu, item, -1};
    sticky = item >= 0;
}

void MenuBar::close() {
    selected = {};
    sticky = false;
}

/* Native MenuSelect adapter (0x103f6): track headings and enabled rows in the open menu. */
void MenuBar::track(int x, int y, int width) {
    if (selected.menu < 0)
        return;
    int heading = headingAt(x, y);
    if (heading >= 0)
        selected.menu = heading;
    selected.speed = -1;
    if (selected.menu == kViewMenu && selected.item == kAnimationSpeedItem &&
        entries.enabled(kViewMenu, kAnimationSpeedItem)) {
        auto bounds = speedMenuBounds(width);
        if (x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h) {
            if (y >= bounds.y + 2 && y < bounds.y + 2 + 5 * 18)
                selected.speed = (y - bounds.y - 2) / 18;
            return;
        }
    }
    selected.item = -1;
    const int left = popupLeft(selected.menu, width);
    if (x >= left && x < left + kMenuWidth && y >= 22) {
        int item = (y - 22) / 18;
        if (item < entries.resource(selected.menu).count && entries.enabled(selected.menu, item) &&
            std::string(entries.resource(selected.menu).items[item].label) != "-")
            selected.item = item;
    }
}

bool MenuBar::press(int x, int y, int width) {
    if (y < 20) {
        const int heading = headingAt(x, y);
        // Clicking the title of an open click-opened menu closes it.
        const int nextMenu = sticky && heading == selected.menu ? -1 : heading;
        close();
        selected.menu = nextMenu;
        return true;
    }
    if (selected.menu >= 0) {
        if (sticky) {
            track(x, y, width);
            if (selected.item < 0)
                close();
        }
        return true;
    }
    return false;
}

MenuBar::Selection MenuBar::release(int x, int y, int width) {
    if (selected.menu < 0)
        return {};
    track(x, y, width);
    if (!sticky && headingAt(x, y) >= 0) {
        sticky = true;
        return {};
    }
    const auto result = selected;
    close();
    return result;
}

void MenuBar::draw(SDL_Renderer *renderer, int width, double animationSpeed,
                   const std::function<void()> &drawClocks) const {
    setGrayscale(renderer, 255);
    drawRectangle(renderer, 0, 0, width, 20);
    setGrayscale(renderer, 0);
    drawRectangle(renderer, 0, 19, width, 1);
    // Native MenuSelect highlight adapter (original call 0x103f6).
    for (int i = 0; i < int(std::size(kHeadingX)); ++i)
        if (entries.visible(i)) {
            const int heading = headingX(i);
            if (i == selected.menu) {
                setGrayscale(renderer, 0);
                drawRectangle(renderer, heading, 0, headingWidth(i), 19);
            }
            setGrayscale(renderer, i == selected.menu ? 255 : 0);
            drawSystemText(renderer, heading, chicago_available ? 1 : 6, entries.resource(i).title);
        }
    drawClocks();
    if (selected.menu >= 0) {
        const auto &m = entries.resource(selected.menu);
        const int left = popupLeft(selected.menu, width);
        setGrayscale(renderer, 255);
        drawRectangle(renderer, left, 20, kMenuWidth, m.count * 18 + 4);
        setGrayscale(renderer, 0);
        drawRectangle(renderer, left, 20, kMenuWidth, m.count * 18 + 4, false);
        for (int i = 0; i < m.count; ++i) {
            bool highlighted = i == selected.item && entries.enabled(selected.menu, i);
            if (highlighted) {
                setGrayscale(renderer, 0);
                drawRectangle(renderer, left + 1, 22 + i * 18, kMenuWidth - 2, 18);
            }
            setGrayscale(renderer, highlighted ? 255 : entries.enabled(selected.menu, i) ? 0 : 150);
            const char *label = m.items[i].label;
            if (std::string(label) == "-") {
                drawRectangle(renderer, left + 3, 34 + i * 18, kMenuWidth - 6, 1);
                continue;
            }
            label = entries.label(selected.menu, i, label);
            if (entries.checked(selected.menu, i))
                drawSystemText(renderer, left + 4, (chicago_available ? 22 : 26) + i * 18, "+");
            drawSystemText(renderer, left + 16, (chicago_available ? 22 : 26) + i * 18, label);
            if (selected.menu == kViewMenu && i == kAnimationSpeedItem) {
                const bool opensLeft = speedMenuBounds(width).x < left;
                drawSystemText(renderer, left + (opensLeft ? 4 : kMenuWidth - 16),
                               (chicago_available ? 22 : 26) + i * 18, opensLeft ? "<" : ">");
            }
            if (m.items[i].shortcut) {
                char key[] = {char(m.items[i].shortcut), 0};
                drawSystemText(renderer, left + kMenuWidth - 16,
                               (chicago_available ? 22 : 26) + i * 18, key);
            }
        }
        if (selected.menu == kViewMenu && selected.item == kAnimationSpeedItem &&
            entries.enabled(kViewMenu, kAnimationSpeedItem)) {
            auto bounds = speedMenuBounds(width);
            setGrayscale(renderer, 255);
            drawRectangle(renderer, bounds.x, bounds.y, bounds.w, bounds.h);
            setGrayscale(renderer, 0);
            drawRectangle(renderer, bounds.x, bounds.y, bounds.w, bounds.h, false);
            constexpr const char *labels[] = {"1x", "1.25x", "1.5x", "1.75x", "2x"};
            for (int i = 0; i < 5; ++i) {
                int y = bounds.y + 2 + i * 18;
                bool highlighted = selected.speed == i;
                if (highlighted) {
                    setGrayscale(renderer, 0);
                    drawRectangle(renderer, bounds.x + 1, y, bounds.w - 2, 18);
                }
                setGrayscale(renderer, highlighted ? 255 : 0);
                int textY = y + (chicago_available ? 0 : 4);
                if (animationSpeed == 1 + i * 0.25)
                    drawSystemText(renderer, bounds.x + 4, textY, "+");
                drawSystemText(renderer, bounds.x + 16, textY, labels[i]);
            }
        }
    }
}
