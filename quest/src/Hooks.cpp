// Puts the board on the right screen in place of the game's leaderboard, and back.
// The way of swapping comes from the Quest port of Hitbloq, see NOTICE.md.

#include "Config.hpp"
#include "Session.hpp"
#include "UI/BoardView.hpp"
#include "UI/Helpers.hpp"
#include "main.hpp"

#include "beatsaber-hook/shared/utils/hooking.hpp"

#include "GlobalNamespace/BeatmapKey.hpp"
#include "GlobalNamespace/BeatmapLevel.hpp"
#include "GlobalNamespace/GameplayModifiers.hpp"
#include "GlobalNamespace/IReadonlyBeatmapData.hpp"
#include "GlobalNamespace/LevelCompletionResults.hpp"
#include "GlobalNamespace/PlatformLeaderboardViewController.hpp"
#include "GlobalNamespace/SoloFreePlayFlowCoordinator.hpp"
#include "HMUI/FlowCoordinator.hpp"
#include "HMUI/ViewController.hpp"
#include "UnityEngine/Resources.hpp"

using namespace GlobalNamespace;
using HMUI::FlowCoordinator;
using HMUI::ViewController;

namespace {
    SafePtrUnity<FlowCoordinator> lastFlow;
    SafePtrUnity<PlatformLeaderboardViewController> game;
    constexpr char const* ButtonName = "ChallengeBoardButton";

    // The menu whose right screen holds either leaderboard
    FlowCoordinator* Flow() {
        auto holds = [](FlowCoordinator* flow) {
            if (!flow || !flow->get_isActivated() || !flow->_rightScreenViewController)
                return false;
            ViewController* right = flow->_rightScreenViewController.unsafePtr();
            return Board::View::Is(right) || (game && right == static_cast<ViewController*>(game.ptr()));
        };
        if (lastFlow && holds(lastFlow.ptr()))
            return lastFlow.ptr();
        for (auto flow : UnityEngine::Resources::FindObjectsOfTypeAll<FlowCoordinator*>())
            if (holds(flow)) {
                lastFlow = flow.unsafePtr();
                return flow;
            }
        return nullptr;
    }

    void Swap() {
        if (auto flow = game ? Flow() : nullptr)
            flow->SetRightScreenViewController(game.ptr(), ViewController::AnimationType::None); // the hook below picks which one
    }

    ViewController* Choose(FlowCoordinator* flow, ViewController* wanted) {
        auto board = il2cpp_utils::try_cast<PlatformLeaderboardViewController>(wanted).value_or(nullptr);
        if (!board)
            return wanted;
        lastFlow = flow;
        game = board;
        return Board::config.show ? Board::View::Get() : wanted;
    }

    void GameBoardShown(PlatformLeaderboardViewController* board) {
        game = board;
        static bool started = false;
        if (!started) {
            started = true;
            Board::Session::Start();
        }
        if (!board->get_transform()->Find(ButtonName)) {
            auto box = Board::UI::Box(board->get_transform(), ButtonName, 0, 0, 34, 5.4f);
            box->set_anchorMin({0.5f, 0});
            box->set_anchorMax({0.5f, 0});
            box->set_pivot({0.5f, 1});
            box->set_anchoredPosition({0, 3});
            Board::UI::Button(box, "Challenge Board", 2.9f, []() { Board::Screen::Show(true); }, "Show The Challenge Board");
        }
        // it can reach the screen without passing the hook below, so swap once it has finished opening
        if (Board::config.show)
            Board::Later([]() {
                if (game && game->get_isActivated() && Board::config.show)
                    Swap();
            });
    }
}

namespace Board::Screen {
    void Show(bool ours) {
        config.show = ours;
        config.Save();
        Swap();
    }
}

MAKE_HOOK_MATCH(SetRightScreen, &FlowCoordinator::SetRightScreenViewController, void, FlowCoordinator* self, ViewController* controller, ViewController::AnimationType animation) {
    auto chosen = controller;
    Board::Guard("Choosing the leaderboard", [&]() { if (self && controller) chosen = Choose(self, controller); });
    SetRightScreen(self, chosen, animation);
}

MAKE_HOOK_MATCH(GameBoardSetData, &PlatformLeaderboardViewController::SetData, void, PlatformLeaderboardViewController* self, ByRef<BeatmapKey> key) {
    GameBoardSetData(self, key);
    Board::Guard("Reading the chosen map", [&]() { Board::View::SetMap(key.heldRef); });
}

MAKE_HOOK_MATCH(GameBoardDidActivate, &PlatformLeaderboardViewController::DidActivate, void, PlatformLeaderboardViewController* self, bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling) {
    GameBoardDidActivate(self, firstActivation, addedToHierarchy, screenSystemEnabling);
    Board::Guard("Adding the button", [&]() { GameBoardShown(self); });
}

MAKE_HOOK_MATCH(SoloFinished, &SoloFreePlayFlowCoordinator::ProcessLevelCompletionResultsAfterLevelDidFinish, void, SoloFreePlayFlowCoordinator* self, LevelCompletionResults* results, IReadonlyBeatmapData* transformed, BeatmapKey key, BeatmapLevel* level, GameplayModifiers* modifiers, bool practice) {
    SoloFinished(self, results, transformed, key, level, modifiers, practice);
    Board::Guard("Planning a refresh", [&]() {
        if (practice || !results || results->levelEndStateType.value__ != LevelCompletionResults::LevelEndStateType::Cleared.value__)
            return;
        // the score first has to reach BeatLeader or ScoreSaber, and then GuildSaber
        Board::After(12, []() { Board::View::Reload(); });
        Board::After(45, []() { Board::View::Reload(); });
    });
}

void Board::InstallHooks() {
    INSTALL_HOOK(logger, SetRightScreen);
    INSTALL_HOOK(logger, GameBoardSetData);
    INSTALL_HOOK(logger, GameBoardDidActivate);
    INSTALL_HOOK(logger, SoloFinished);
}
