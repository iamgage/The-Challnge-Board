#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Api.hpp"

// Saves level playlists where PlaylistManager keeps its own.
namespace Board::Playlists {
    bool Has(std::string const& guild, std::string const& cat, Api::Level const& level, bool unpassed);
    void Save(int guildId, std::string const& guild, std::string const& cat, Api::Level const& level, int unpassedBy, std::function<void(std::string)> done);
    // One at a time. step says which one is next and returns false to stop.
    void SaveAll(int guildId, std::string const& guild, std::string const& cat, std::vector<Api::Level> const& levels, std::function<bool(int)> step, std::function<void(std::string)> done);
}
