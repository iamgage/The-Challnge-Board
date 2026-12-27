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
#include "HMUI/Screen.hpp"
#include "HMUI/ScreenSystem.hpp"
#include "HMUI/ViewController.hpp"
#include "UnityEngine/GameObject.hpp"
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

    bool Visible(ViewController* controller) { return controller && controller->get_gameObject()->get_activeInHierarchy(); }
    ViewController* Wanted() { return Board::config.show ? Board::View::Get() : static_cast<ViewController*>(game.ptr()); }
    ViewController* Other() { return Board::config.show ? static_cast<ViewController*>(game.ptr()) : Board::View::Get(); }

    void Describe(char const* when, FlowCoordinator* flow, HMUI::Screen* screen) {
        logger.info("{}: want {}, wanted visible {}, other visible {}, menu has it {}, screen has it {}", when, Board::config.show ? "ours" : "the game's", Visible(Wanted()), Visible(Other()),
            flow->_rightScreenViewController.unsafePtr() == Wanted(), screen && screen->_rootViewController.unsafePtr() == Wanted());
    }

    // The menu can note down a board that never made it onto the screen, for example when it was asked for while the
    // menu was still opening. Asking for that same board again then does nothing, so go by what is really showing.
    void Swap() {
        auto flow = game ? Flow() : nullptr;
        if (!flow && game && lastFlow && lastFlow->get_isActivated())
            flow = lastFlow.ptr();
        if (!flow) {
            logger.error("Found no menu to switch the leaderboard in");
            return;
        }
        HMUI::Screen* screen = flow->_screenSystem ? flow->_screenSystem->get_rightScreen().unsafePtr() : nullptr;
        Describe("Before", flow, screen);
        if (!Visible(Other()))
            return; // already switched, or you left the menu
        if (flow->_rightScreenViewController.unsafePtr() == Wanted() || (screen && screen->_rootViewController.unsafePtr() == Wanted()))
            flow->SetRightScreenViewController(nullptr, ViewController::AnimationType::None);
        flow->SetRightScreenViewController(game.ptr(), ViewController::AnimationType::None); // the hook below picks which one

        Board::After(0.3f, []() {
            auto flow = lastFlow && game ? lastFlow.ptr() : nullptr;
            if (!flow || !flow->_screenSystem)
                return;
            auto screen = flow->_screenSystem->get_rightScreen().unsafePtr();
            Describe("After", flow, screen);
            if (!Visible(Other()) || !flow->get_isActivated() || !screen)
                return; // it worked, or you left the menu
            logger.warn("The menu did not switch, so changing the screen itself");
            if (auto other = Other(); other->get_isActivated())
                other->__Deactivate(true, true, false);
            screen->SetRootViewController(nullptr, ViewController::AnimationType::None);
            screen->SetRootViewController(Wanted(), ViewController::AnimationType::None);
            Describe("Forced", flow, screen);
        });
    }

    // BeatLeader builds its screen up to a second after the game's board first opens. Taking the board away before
    // that, in the middle of a click on it, or while the menu is still moving goes wrong, so wait for all three.
    void SwapSoon() {
        if (swapping)
            return;
        swapping = true;
        auto asked = std::chrono::steady_clock::now();
        BSML::MainThreadScheduler::ScheduleUntil(
            [asked]() {
                auto now = std::chrono::steady_clock::now();
                bool moving = lastFlow && lastFlow->get_isInTransition();
                return (now - openedAt > std::chrono::milliseconds(1500) && !moving) || now - asked > std::chrono::seconds(4);
            },
            []() {
                swapping = false;
                Board::Guard("Switching", Swap);
            }
        );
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
            SwapSoon();
    }
}

namespace Board::Screen {
    void Show(bool ours) {
        config.show = ours;
        config.Save();
        logger.info("Pressed the arrow for {}", ours ? "ours" : "the game's");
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
