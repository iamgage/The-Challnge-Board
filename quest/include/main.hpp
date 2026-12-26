#pragma once

#include <exception>
#include <functional>

#include "beatsaber-hook/shared/utils/il2cpp-utils.hpp"
#include "paper2_scotland2/shared/logger.hpp"

inline constexpr auto logger = Paper::ConstLoggerContext("ChallengeBoard");

namespace Board {
    // Nothing thrown by this mod may reach the game.
    template <class F>
    void Guard(char const* what, F&& run) {
        try {
            run();
        } catch (std::exception const& e) {
            logger.error("{}: {}", what, e.what());
        } catch (...) {
            logger.error("{}: unknown error", what);
        }
    }

    // Runs on the game's main thread, now or after some seconds.
    void Later(std::function<void()> run);
    void After(float seconds, std::function<void()> run);

    void InstallHooks();
}
