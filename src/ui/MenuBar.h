#ifndef BC_MENU_BAR_H
#define BC_MENU_BAR_H

#include <SDL3/SDL_rect.h>
#include <functional>

struct OriginalMenu;
struct SDL_Renderer;

class MenuBar {
  public:
    static constexpr int kViewMenu = 9, kAnimationSpeedItem = 0;
    static constexpr int kDebugMenu = 10;

    struct Entries {
        std::function<const OriginalMenu &(int)> resource;
        std::function<bool(int)> visible;
        std::function<bool(int, int)> enabled;
        std::function<const char *(int, int, const char *)> label;
        std::function<bool(int, int)> checked;
    };

    struct Selection {
        int menu = -1, item = -1, speed = -1;
    };

    explicit MenuBar(Entries entries);
    const Selection &selection() const {
        return selected;
    }

    bool isOpen() const {
        return selected.menu >= 0;
    }

    bool isSticky() const {
        return sticky;
    }

    void open(int menu, int item = -1);
    void close();
    bool press(int x, int y, int width);
    void track(int x, int y, int width);
    Selection release(int x, int y, int width);
    void draw(SDL_Renderer *renderer, int width, double animationSpeed,
              const std::function<void()> &drawClocks) const;

    static int headingX(int index);
    static int headingWidth(int index);
    static int popupLeft(int index, int width);
    int headingAt(int x, int y) const;
    static SDL_Rect speedMenuBounds(int width);

  private:
    Entries entries;
    Selection selected;
    // Native extension: a menu released over its title stays open for click-to-select.
    bool sticky = false;
};

#endif
