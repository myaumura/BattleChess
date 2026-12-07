#ifndef BC_UI_STATE_H
#define BC_UI_STATE_H

#include "ui/components/ResourceDialog.h"
#include "ui/TextDialog.h"
#include "ui/SetupUI.h"
#include <string>

struct UIState {
    explicit UIState(bool flat) : flat(flat) {
    }

    bool flat;
    int menu = -1, menuItem = -1, speedMenuItem = -1;
    // Native extension: a menu released over its title stays open for click-to-select.
    bool menuSticky = false;
    const int menuIds[7] = {401, 402, 403, 404, 400, 405, 406};
    const int menuX[7] = {30, 80, 130, 220, 8, 30, 275};
    const int menuWidth[7] = {45, 45, 80, 45, 18, 160, 60};

    float mouseX = 0, mouseY = 0;
    bool editing = false, previousFlat = false;
    SetupUI setup{};

    TextDialog textDialog;
    int alertId = 0, confirmAction = 0;
    ResourceDialogButton dialogButton;
    std::string message;
    bool fileWaiting = false;
};

#endif
