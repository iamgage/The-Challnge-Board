#pragma once

#include "GlobalNamespace/BeatmapKey.hpp"
#include "HMUI/ViewController.hpp"
#include "custom-types/shared/macros.hpp"

// The board shown on the right screen in place of the game's own leaderboard.
DECLARE_CLASS_CODEGEN(ChallengeBoard, BoardView, HMUI::ViewController) {
    DECLARE_OVERRIDE_METHOD_MATCH(void, DidActivate, &HMUI::ViewController::DidActivate, bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling);
    DECLARE_OVERRIDE_METHOD_MATCH(void, DidDeactivate, &HMUI::ViewController::DidDeactivate, bool removedFromHierarchy, bool screenSystemDisabling);
};

namespace Board::View {
    // Made on first use
    HMUI::ViewController* Get();
    bool Is(HMUI::ViewController* controller);
    void SetMap(GlobalNamespace::BeatmapKey const& key);
    // Loads everything again, after a play
    void Reload();
}

namespace Board::Screen {
    // Swaps between this board and the game's own one, and remembers the choice
    void Show(bool ours);
}
