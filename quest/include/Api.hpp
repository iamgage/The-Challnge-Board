#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

// The website's /api answers. Every callback runs on the main thread.
namespace Board::Api {
    inline constexpr char const* Site = "https://challenge-board.gagecorduckstreams.workers.dev";

    struct Player { int id = 0; std::string name; int lvl = 0; std::string color; int rank = 0, passes = 0; float points = 0; bool est = false; std::string next; };
    struct Map { int id = 0, lvl = 0; std::vector<std::string> cats; std::string name, mapper, hash, mode, diff; bool review = false; float minAcc = 0; };
    struct Score { int rank = 0, id = 0; std::string name; int lvl = 0; int score = 0; std::optional<float> acc; bool fc = false; int miss = 0; std::string mods, status; bool cheese = false; int cut = -1; int64_t at = 0; std::string bl; };
    struct Other { std::string small; int lvl = 0; };
    struct MapBoard { bool ranked = false; std::optional<Map> map; int page = 1, pages = 1, total = 0; std::vector<Score> rows; std::optional<Score> mine; std::vector<Other> others; };
    struct Players { int page = 1, pages = 1, total = 0; std::vector<Player> rows; };
    struct Cat { std::string id, name; };
    struct Guild { int id = 0; std::string name, small; std::vector<Cat> cats; };
    struct Level { int id = 0, order = 0; std::string name; int total = 0; };
    struct Levels { int guild = 0; std::vector<Level> levels; std::map<std::string, std::vector<Level>> catLevels; std::vector<Guild> guilds; };
    struct Pick : Map { int chance = 0; std::string why; };
    struct Picks { std::string summary; std::vector<Pick> picks; };

    // The error is empty when there is a value.
    template <class T>
    using Done = std::function<void(std::optional<T>, std::string)>;

    void GetLevels(int guild, Done<Levels> done);
    void GetMap(int guild, std::string const& hash, std::string const& mode, std::string const& diff, int page, int me, Done<MapBoard> done);
    void GetPlayers(int guild, std::string const& cat, int page, int size, Done<Players> done);
    void GetPlayer(int guild, int id, Done<Player> done);
    void GetPicks(int guild, int player, std::string const& cat, std::vector<int> const& skip, Done<Picks> done);
    void GetPlaylist(int guild, int level, int unpassedBy, Done<std::string> done);
    // GuildSaber player number from a BeatLeader, Steam or Meta id
    void Resolve(std::string const& platformId, Done<int> done);
    // The main BeatLeader account behind a linked Quest account or a custom profile name
    void BeatLeaderMain(std::string const& id, Done<std::string> done);
    // Download address and BeatSaver key of this exact map version
    struct Download { std::string key, url; };
    void FindDownload(std::string const& hash, Done<Download> done);
    void GetBytes(std::string const& url, Done<std::vector<uint8_t>> done);
}
