// Puts the board on the right screen in place of the game's leaderboard, and back.
// The way of swapping comes from the Quest port of Hitbloq, see NOTICE.md.

#include <algorithm>
#include <chrono>

#include "Config.hpp"
#include "Session.hpp"
#include "UI/BoardView.hpp"
#include "UI/Helpers.hpp"
#include "main.hpp"

#include "beatsaber-hook/shared/utils/hooking.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"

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
    constexpr char const* ArrowName = "ChallengeBoardArrow";
    std::chrono::steady_clock::time_point openedAt{};
    bool swapping = false;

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
                lastFlow = flow;
                return flow;
            }
        return nullptr;
    }

    void Swap() {
        auto flow = game ? Flow() : nullptr;
        if (!flow && game && lastFlow) {
            logger.warn("Neither leaderboard seems to be on screen, using the last menu that showed one");
            flow = lastFlow.ptr();
        }
        if (!flow)
            logger.error("Found no menu to switch the leaderboard in");
        else
            flow->SetRightScreenViewController(game.ptr(), ViewController::AnimationType::None); // the hook below picks which one
    }

    // BeatLeader builds its screen up to a second after the game's board first opens. Taking the board away before
    // that, or in the middle of a click on it, can crash the game, so wait for both.
    void SwapSoon() {
        if (swapping)
            return;
        swapping = true;
        logger.info("Pressed the arrow");
        BSML::MainThreadScheduler::ScheduleUntil([]() { return std::chrono::steady_clock::now() - openedAt > std::chrono::milliseconds(1500); }, []() {
            swapping = false;
            logger.info("Switching to {}", Board::config.show ? "The Challenge Board" : "the other leaderboards");
            Board::Guard("Switching", Swap);
            logger.info("Switched");
        });
    }

    // Just right of the game's board, halfway up, clear of BeatLeader's own buttons
    void AddArrow(PlatformLeaderboardViewController* board) {
        auto root = board->get_transform();
        if (root->Find(ArrowName))
            return;
        float x = 0, half = 44;
        if (auto header = root->Find("HeaderPanel")) {
            auto rect = header->GetComponent<UnityEngine::RectTransform*>();
            x = root->InverseTransformPoint(rect->TransformPoint({rect->get_rect().get_center().x, 0, 0})).x;
            half = std::max(half, rect->get_rect().get_width() / 2);
        }
        Board::UI::Arrow(root, ArrowName, x + half + 6, []() { Board::Screen::Show(true); });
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
        openedAt = std::chrono::steady_clock::now();
        static bool started = false;
        if (!started) {
            started = true;
            Board::Session::Start();
        }
        AddArrow(board);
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
        SwapSoon();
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
