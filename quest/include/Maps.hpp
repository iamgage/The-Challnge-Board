#pragma once

#include <functional>
#include <string>

#include "Api.hpp"

namespace Board::Maps {
    // False while the game is still reading your songs
    bool Ready();
    bool Has(std::string const& hash);
    // Downloads the map and waits until the game has loaded it. The text is what to tell the player.
    void Install(Api::Pick const& pick, std::function<void(bool, std::string)> done);
    // Opens the map in the song list on the ranked difficulty.
    void Open(Api::Pick const& pick, std::function<void(bool, std::string)> done);
}
