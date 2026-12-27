#include "main.hpp"

#include "Config.hpp"
#include "Session.hpp"

#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "custom-types/shared/register.hpp"
#include "scotland2/shared/modloader.h"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

namespace Board {
    void Later(std::function<void()> run) {
        BSML::MainThreadScheduler::Schedule([run = std::move(run)]() { Guard("A task", run); });
    }
    void After(float seconds, std::function<void()> run) {
        BSML::MainThreadScheduler::ScheduleAfterTime(seconds, [run = std::move(run)]() { Guard("A task", run); });
    }
}

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    Board::Guard("Reading the settings", []() { Board::config.Load(); });
}

extern "C" __attribute__((visibility("default"))) void late_load() noexcept {
    Paper::Logger::RegisterFileContextId("ChallengeBoard");
    il2cpp_functions::Init();
    BSML::Init();
    custom_types::Register::AutoRegister();
    Board::InstallHooks();
    logger.info("The Challenge Board {} loaded", VERSION);
}
