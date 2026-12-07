add_library(recovered_core STATIC
    lib/RecoveredCore.cpp
    lib/Board.cpp
    lib/Game.cpp
    lib/Book.cpp
    lib/Adjudication.cpp
    lib/TimeControl.cpp
    lib/ModemProtocol.cpp
    lib/ModemSession.cpp
    lib/SearchMoves.cpp
    lib/Evaluation.cpp
    lib/Search.cpp
    lib/SaveGame.cpp
    lib/SetupBoard.cpp
    lib/Animation.cpp
    lib/AnimationPlan.cpp
)

target_include_directories(recovered_core PUBLIC lib)

if(BC_BUILD_APP)
    add_library(presentation STATIC
        lib/Presentation.cpp
        "${BC_DATA_DIR}/original.hpp"
        "${BC_DATA_DIR}/bitmap_fonts.hpp"
    )

    target_include_directories(presentation PUBLIC
        lib
        "${BC_DATA_DIR}"
    )
endif()
