#include "Api.hpp"

#include <algorithm>
#include <cctype>

#include "main.hpp"

#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"
#include "web-utils/shared/WebUtils.hpp"

namespace Board::Api {
    namespace {
        using Json = rapidjson::Value;
        constexpr char const* UserAgent = "ChallengeBoardQuest/" VERSION " (+https://github.com/iamgage/The-Challnge-Board)";
        constexpr char const* Unreachable = "Could not reach The Challenge Board";

        Json const* Find(Json const& o, char const* key) {
            if (!o.IsObject())
                return nullptr;
            auto it = o.FindMember(key);
            return it == o.MemberEnd() || it->value.IsNull() ? nullptr : &it->value;
        }
        std::string Str(Json const& o, char const* key) {
            auto v = Find(o, key);
            if (!v)
                return "";
            if (v->IsString())
                return std::string(v->GetString(), v->GetStringLength());
            return v->IsInt64() ? std::to_string(v->GetInt64()) : "";
        }
        double Num(Json const& o, char const* key, double fallback = 0) {
            auto v = Find(o, key);
            return v && v->IsNumber() ? v->GetDouble() : fallback;
        }
        int Int(Json const& o, char const* key, int fallback = 0) { return (int) Num(o, key, fallback); }
        bool Yes(Json const& o, char const* key) {
            auto v = Find(o, key);
            return v && ((v->IsBool() && v->GetBool()) || (v->IsNumber() && v->GetDouble() != 0));
        }
        template <class F>
        void Each(Json const& o, char const* key, F&& run) {
            auto v = Find(o, key);
            if (v && v->IsArray())
                for (auto const& item : v->GetArray())
                    run(item);
        }

        void ReadMap(Json const& o, Map& m) {
            m.id = Int(o, "id"); m.lvl = Int(o, "lvl");
            Each(o, "cats", [&](Json const& c) { if (c.IsString()) m.cats.emplace_back(c.GetString()); });
            m.name = Str(o, "name"); m.mapper = Str(o, "mapper"); m.hash = Str(o, "hash"); m.mode = Str(o, "mode"); m.diff = Str(o, "diff");
            m.review = Yes(o, "review"); m.minAcc = (float) Num(o, "minAcc");
        }
        Score ReadScore(Json const& o) {
            Score s;
            s.rank = Int(o, "rank"); s.id = Int(o, "id"); s.name = Str(o, "name"); s.lvl = Int(o, "lvl"); s.score = Int(o, "score");
            if (auto acc = Find(o, "acc"); acc && acc->IsNumber())
                s.acc = (float) acc->GetDouble();
            s.fc = Yes(o, "fc"); s.miss = Int(o, "miss"); s.mods = Str(o, "mods"); s.status = Str(o, "status"); s.cheese = Yes(o, "cheese");
            s.cut = Int(o, "cut", -1); s.at = (int64_t) Num(o, "at"); s.bl = Str(o, "bl");
            return s;
        }
        Player ReadPlayer(Json const& o) {
            Player p;
            p.id = Int(o, "id"); p.name = Str(o, "name"); p.lvl = Int(o, "lvl"); p.color = Str(o, "color"); p.rank = Int(o, "rank");
            p.passes = Int(o, "passes"); p.points = (float) Num(o, "points"); p.est = Yes(o, "est");
            if (auto next = Find(o, "next"))
                p.next = Str(*next, "name");
            return p;
        }
        Level ReadLevel(Json const& o) { return {Int(o, "id"), Int(o, "order"), Str(o, "name"), Int(o, "total")}; }

        WebUtils::URLOptions Options(std::string const& url, int timeout) {
            WebUtils::URLOptions options(url, std::string(UserAgent), timeout);
            options.noEscape = true;
            return options;
        }

        // Reads the answer on the web thread, then hands it over on the main thread.
        template <class T>
        void Fetch(std::string const& url, Done<T> done, std::function<T(std::string const&)> read) {
            WebUtils::GetAsync<WebUtils::StringResponse>(Options(url, 40), [url, done, read](WebUtils::StringResponse response) {
                std::optional<T> value;
                std::string error;
                try {
                    if (response.IsSuccessful() && response.responseData) {
                        value = read(*response.responseData);
                    } else {
                        error = Unreachable;
                        if (response.responseData) {
                            rapidjson::Document d;
                            d.Parse(response.responseData->c_str());
                            if (!d.HasParseError())
                                if (auto said = Str(d, "error"); !said.empty())
                                    error = said;
                        }
                        logger.warn("{} answered {}", url, response.get_HttpCode());
                    }
                } catch (std::exception const& e) {
                    error = "The board sent something unexpected";
                    logger.warn("Reading {} failed: {}", url, e.what());
                }
                Later([done, value = std::move(value), error]() { done(value, error); });
            });
        }

        template <class T>
        void FetchJson(std::string const& url, Done<T> done, std::function<T(Json const&)> read) {
            Fetch<T>(url, done, [read](std::string const& text) {
                rapidjson::Document d;
                d.Parse(text.c_str());
                if (d.HasParseError())
                    throw std::runtime_error("not JSON");
                return read(d);
            });
        }

        std::string Url(int guild, std::string const& path) {
            return std::string(Site) + "/api" + path + (path.find('?') == std::string::npos ? "?" : "&") + "g=" + std::to_string(guild);
        }
    }

    void GetLevels(int guild, Done<Levels> done) {
        FetchJson<Levels>(Url(guild, "/levels"), done, [](Json const& o) {
            Levels l;
            l.guild = Int(o, "guild");
            Each(o, "levels", [&](Json const& x) { l.levels.push_back(ReadLevel(x)); });
            if (auto cats = Find(o, "catLevels"); cats && cats->IsObject())
                for (auto const& cat : cats->GetObject())
                    if (cat.value.IsArray())
                        for (auto const& x : cat.value.GetArray())
                            l.catLevels[cat.name.GetString()].push_back(ReadLevel(x));
            Each(o, "guilds", [&](Json const& x) {
                Guild g{Int(x, "id"), Str(x, "name"), Str(x, "small"), {}};
                Each(x, "cats", [&](Json const& c) { g.cats.push_back({Str(c, "id"), Str(c, "name")}); });
                l.guilds.push_back(std::move(g));
            });
            return l;
        });
    }

    void GetMap(int guild, std::string const& hash, std::string const& mode, std::string const& diff, int page, int me, Done<MapBoard> done) {
        FetchJson<MapBoard>(
            Url(guild, "/mod/map?hash=" + hash + "&mode=" + mode + "&diff=" + diff + "&page=" + std::to_string(page) + "&me=" + std::to_string(me)), done,
            [](Json const& o) {
                MapBoard b;
                b.ranked = Yes(o, "ranked");
                if (auto map = Find(o, "map"); map && map->IsObject())
                    ReadMap(*map, b.map.emplace());
                if (auto board = Find(o, "board")) {
                    b.page = Int(*board, "page", 1); b.pages = Int(*board, "pages", 1); b.total = Int(*board, "total");
                    Each(*board, "rows", [&](Json const& x) { b.rows.push_back(ReadScore(x)); });
                }
                if (auto mine = Find(o, "mine"); mine && mine->IsObject())
                    b.mine = ReadScore(*mine);
                Each(o, "others", [&](Json const& x) { b.others.push_back({Str(x, "small"), Int(x, "lvl")}); });
                return b;
            }
        );
    }

    void GetPlayers(int guild, std::string const& cat, int page, int size, Done<Players> done) {
        FetchJson<Players>(Url(guild, "/players?cat=" + cat + "&page=" + std::to_string(page) + "&size=" + std::to_string(size)), done, [](Json const& o) {
            Players p;
            p.page = Int(o, "page", 1); p.pages = Int(o, "pages", 1); p.total = Int(o, "total");
            Each(o, "players", [&](Json const& x) { p.rows.push_back(ReadPlayer(x)); });
            return p;
        });
    }

    void GetPlayer(int guild, int id, Done<Player> done) {
        FetchJson<Player>(Url(guild, "/player/" + std::to_string(id)), done, ReadPlayer);
    }

    void GetPicks(int guild, int player, std::string const& cat, std::vector<int> const& skip, Done<Picks> done) {
        std::string ids;
        for (int id : skip)
            ids += (ids.empty() ? "" : ",") + std::to_string(id);
        FetchJson<Picks>(Url(guild, "/suggest/" + std::to_string(player) + "?cat=" + cat + "&skip=" + ids), done, [](Json const& o) {
            Picks p;
            p.summary = Str(o, "summary");
            Each(o, "picks", [&](Json const& x) {
                Pick pick;
                ReadMap(x, pick);
                pick.chance = Int(x, "chance"); pick.why = Str(x, "why");
                p.picks.push_back(std::move(pick));
            });
            return p;
        });
    }

    void GetPlaylist(int guild, int level, int unpassedBy, Done<std::string> done) {
        Fetch<std::string>(
            Url(guild, "/level/" + std::to_string(level) + "/playlist" + (unpassedBy > 0 ? "?me=" + std::to_string(unpassedBy) : "")), done,
            [](std::string const& text) { return text; }
        );
    }

    void Resolve(std::string const& platformId, Done<int> done) {
        FetchJson<int>(Url(1, "/resolve?bl=" + platformId), done, [](Json const& o) {
            int id = Int(o, "id");
            if (id <= 0)
                throw std::runtime_error("no player");
            return id;
        });
    }

    void BeatLeaderMain(std::string const& id, Done<std::string> done) {
        FetchJson<std::string>("https://api.beatleader.xyz/player/" + id + "?stats=false", done, [](Json const& o) { return Str(o, "id"); });
    }

    void FindDownload(std::string const& hash, Done<Download> done) {
        std::string wanted = hash;
        std::transform(wanted.begin(), wanted.end(), wanted.begin(), [](unsigned char c) { return std::tolower(c); });
        FetchJson<Download>("https://api.beatsaver.com/maps/hash/" + wanted, done, [wanted](Json const& o) {
            Download found;
            found.key = Str(o, "id");
            Each(o, "versions", [&](Json const& v) {
                auto h = Str(v, "hash");
                std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return std::tolower(c); });
                if (h == wanted)
                    found.url = Str(v, "downloadURL");
            });
            return found;
        });
    }

    void GetBytes(std::string const& url, Done<std::vector<uint8_t>> done) {
        WebUtils::GetAsync<WebUtils::DataResponse>(Options(url, 120), [url, done](WebUtils::DataResponse response) {
            std::optional<std::vector<uint8_t>> bytes;
            if (response.IsSuccessful() && response.responseData)
                bytes = std::move(*response.responseData);
            Later([done, bytes = std::move(bytes)]() { done(bytes, bytes ? "" : "That download did not work. Try again."); });
        });
    }
}
