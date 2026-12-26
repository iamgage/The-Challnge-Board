#pragma once

#include <functional>
#include <optional>
#include <string>

#include "Api.hpp"
#include "UnityEngine/Color.hpp"

// Who is playing. Found from the BeatLeader mod or the Meta account, or picked by hand.
namespace Board::Session {
    std::optional<Api::Player> const& Player();
    std::string const& Problem();
    int Id();
    Api::Guild& Guild();
    bool LevelUp();
    UnityEngine::Color Accent();

    void SetListener(std::function<void()> changed);
    void Start();
    void Refresh(bool force = false, std::function<void()> done = nullptr);
    void SwitchGuild(Api::Guild const& guild);
    // Takes a BeatLeader, ScoreSaber or Challenge Board profile link, or a BeatLeader/Steam id
    void Link(std::string text, std::function<void(bool, std::string)> done);
    void FindAgain(std::function<void(bool, std::string)> done);
}
