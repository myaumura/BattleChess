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
    bool rotateFlat = false, autoRotate = false, rotate3D = false;
    bool showCoordinates = true, showCaptured = true;
    bool showLegalMoves = false;

    float mouseX = 0;
    float mouseY = 0;
    bool editing = false;
    bool previousFlat = false;
    SetupUI setup{};

    TextDialog textDialog;
    int alertId = 0;
    bool centerAlert = false;
    int confirmAction = 0;
    ResourceDialogButton dialogButton;
    std::string message;
    bool fileWaiting = false;
};

#endif
