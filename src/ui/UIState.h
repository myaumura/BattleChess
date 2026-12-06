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
    // The perspective view hosts the animations while both boards are shown.
    bool bothBoards = false;
    bool flatBeforeBoth = false;
    bool rotateFlat = false, autoRotate = false;
    bool showCoordinates = true, showCaptured = true;

    int menu = -1;
    int menuItem = -1;
    int speedMenuItem = -1;
    // Native extension: a menu released over its title stays open for click-to-select.
    bool menuSticky = false;
    const int menuIds[7] = {401, 402, 403, 404, 400, 405, 406};
    const int menuX[9] = {30, 80, 130, 220, 8, 30, 275, 340, 275};
    const int menuWidth[9] = {45, 45, 80, 45, 18, 160, 60, 65, 60};

    float mouseX = 0;
    float mouseY = 0;
    bool editing = false;
    bool previousFlat = false;
    SetupUI setup{};

    TextDialog textDialog;
    int alertId = 0;
    int confirmAction = 0;
    ResourceDialogButton dialogButton;
    std::string message;
    bool fileWaiting = false;
};

#endif
