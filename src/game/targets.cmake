add_library(recovered_core STATIC
    src/game/RecoveredCore.cpp
    src/game/Board.cpp
    src/game/Game.cpp
    src/game/search/Book.cpp
    src/game/Adjudication.cpp
    src/game/TimeControl.cpp
    src/system/ModemProtocol.cpp
    src/system/ModemSession.cpp
    src/game/search/SearchMoves.cpp
    src/game/search/Evaluation.cpp
    src/game/search/Search.cpp
    src/game/SaveGame.cpp
    src/game/SetupBoard.cpp
    src/drawing/Animation.cpp
    src/drawing/AnimationMovePreparation.cpp
    src/drawing/AnimationPlan.cpp
    src/drawing/animation/ActiveAnimationNodes.cpp
    src/drawing/animation/AnimationGraphBuilder.cpp
    src/drawing/animation/AnimationNode.cpp
    src/drawing/animation/AnimationNodePlayback.cpp
    src/drawing/animation/CaptureAnimationPlan.cpp
    src/drawing/animation/MoveAnimationPlan.cpp
)

target_link_libraries(recovered_core PRIVATE native_files)

target_include_directories(recovered_core PUBLIC
    src/game
    src/game/search
    src/drawing
    src/system
)

if(BC_BUILD_APP)
    add_library(presentation STATIC
        src/drawing/Presentation.cpp
        "${BC_DATA_DIR}/original.hpp"
        "${BC_DATA_DIR}/bitmap_fonts.hpp"
    )

    target_include_directories(presentation PUBLIC
        src/drawing
        "${BC_DATA_DIR}"
    )
endif()
