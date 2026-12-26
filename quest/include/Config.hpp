#pragma once

#include <string>
#include <vector>

namespace Board {
    struct Config {
        bool show = false;       // show this board instead of the game's one
        int guild = 1;
        int player = 0;          // GuildSaber player picked by hand, 0 finds you automatically
        int lastLevel = 0, lastLevelGuild = 0;
        std::vector<int> skipped;

        void Load();
        void Save() const;
    };
    extern Config config;
}
