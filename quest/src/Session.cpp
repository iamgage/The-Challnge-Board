#include "Session.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <regex>

#include "Config.hpp"
#include "UI/Helpers.hpp"
#include "main.hpp"

#include "GlobalNamespace/IPlatformUserModel.hpp"
#include "GlobalNamespace/PlatformLeaderboardsModel.hpp"
#include "GlobalNamespace/UserInfo.hpp"
#include "System/Threading/CancellationToken.hpp"
#include "System/Threading/Tasks/Task_1.hpp"
#include "UnityEngine/Resources.hpp"

namespace Board::Session {
    namespace {
        using Clock = std::chrono::steady_clock;
        using Ids = std::shared_ptr<std::vector<std::string>>;

        std::optional<Api::Player> player;
        std::string problem;
        int id = 0;
        Api::Guild guild;
        int turn = 0;
        bool loading = false;
        Clock::time_point loadedAt{}, levelUpAt{};
        std::vector<std::function<void()>> waiting;
        std::function<void()> listener;

        bool Digits(std::string const& s) {
            return !s.empty() && s.size() <= 20 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
        }
        void Add(std::vector<std::string>& ids, std::string const& id) {
            if (Digits(id) && id != "0" && std::find(ids.begin(), ids.end(), id) == ids.end())
                ids.push_back(id);
        }

        // The player the BeatLeader mod is signed in as (PlayerController::currentPlayer). Only the id at the
        // start of it is read, and only when it is stored in place, so no pointer is ever followed.
        std::string BeatLeaderModId() {
            constexpr char const* name = "_ZN16PlayerController13currentPlayerE";
            void* symbol = nullptr;
            if (void* handle = dlopen("libbl.so", RTLD_NOW | RTLD_NOLOAD))
                symbol = dlsym(handle, name);
            if (!symbol)
                symbol = dlsym(RTLD_DEFAULT, name);
            if (!symbol)
                return "";
            auto bytes = static_cast<unsigned char const*>(symbol);
            size_t size = bytes[0] >> 1;
            if ((bytes[0] & 1) || size == 0 || size > 20)
                return "";
            std::string found(reinterpret_cast<char const*>(bytes + 1), size);
            return Digits(found) ? found : "";
        }

        // The Meta account number, which the game gets a moment after it starts.
        void MetaId(std::function<void(std::string)> done) {
            using Task = System::Threading::Tasks::Task_1<GlobalNamespace::UserInfo*>;
            Task* task = nullptr;
            Guard("Asking for the Meta account", [&]() {
                for (auto model : UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::PlatformLeaderboardsModel*>()) {
                    if (!model || !model->_platformUserModel)
                        continue;
                    task = model->_platformUserModel->GetUserInfo(System::Threading::CancellationToken::get_None());
                    if (task)
                        break;
                }
            });
            if (!task) {
                done("");
                return;
            }
            auto held = std::make_shared<SafePtr<Task>>(task);
            auto check = std::make_shared<std::function<void(int)>>();
            *check = [held, done, check](int tries) {
                std::string found;
                bool finished = false;
                Guard("Reading the Meta account", [&]() {
                    auto task = held->ptr();
                    finished = task->get_IsCompleted();
                    if (finished && task->get_IsCompletedSuccessfully())
                        if (auto info = task->get_ResultOnSuccess(); info && info->platformUserId)
                            found = static_cast<std::string>(info->platformUserId);
                });
                if (finished || tries >= 20) {
                    done(found);
                    auto self = check; // breaks the loop that keeps this function alive, once it has returned
                    Later([self]() { *self = nullptr; });
                    return;
                }
                After(0.5f, [check, tries]() { if (*check) (*check)(tries + 1); });
            };
            (*check)(0);
        }

        // Asks GuildSaber about each id in turn; 0 when none is known.
        void ResolveFirst(Ids ids, size_t at, std::function<void(int, std::string)> done, std::string error = "") {
            if (at >= ids->size()) {
                done(0, error);
                return;
            }
            Api::Resolve((*ids)[at], [ids, at, done](std::optional<int> found, std::string error) {
                if (found)
                    done(*found, "");
                else
                    ResolveFirst(ids, at + 1, done, error);
            });
        }

        // A Quest account is often linked to a Steam one, and GuildSaber only knows the main account.
        void Mains(Ids ids, size_t at, Ids mains, std::function<void()> done) {
            if (at >= ids->size()) {
                done();
                return;
            }
            Api::BeatLeaderMain((*ids)[at], [ids, at, mains, done](std::optional<std::string> main, std::string) {
                if (main && std::find(ids->begin(), ids->end(), *main) == ids->end())
                    Add(*mains, *main);
                Mains(ids, at + 1, mains, done);
            });
        }

        void ResolveAny(Ids ids, std::function<void(int, std::string)> done) {
            ResolveFirst(ids, 0, [ids, done](int found, std::string error) {
                if (found) {
                    done(found, "");
                    return;
                }
                auto mains = std::make_shared<std::vector<std::string>>();
                Mains(ids, 0, mains, [mains, done, error]() {
                    if (mains->empty())
                        done(0, error);
                    else
                        ResolveFirst(mains, 0, done);
                });
            });
        }

        void Detect(std::function<void(int, std::string)> done) {
            if (config.player > 0) {
                done(config.player, "");
                return;
            }
            MetaId([done](std::string meta) {
                auto ids = std::make_shared<std::vector<std::string>>();
                Add(*ids, BeatLeaderModId());
                Add(*ids, meta);
                logger.info("Looking you up with {} account(s)", ids->size());
                if (ids->empty())
                    done(0, "Press Account to link your profile");
                else
                    ResolveAny(ids, [done](int found, std::string) { done(found, found ? "" : "Not found. Press Account to link your profile"); });
            });
        }

        void Finish() {
            loading = false;
            auto callbacks = std::move(waiting);
            waiting.clear();
            if (listener)
                listener();
            for (auto& callback : callbacks)
                callback();
        }

        void LoadPlayer(int now) {
            Api::GetPlayer(config.guild, id, [now](std::optional<Api::Player> found, std::string error) {
                if (now != turn)
                    return; // the guild or account changed while this was loading
                if (found) {
                    int level = found->est ? 0 : found->lvl;
                    if (level > 0) {
                        if (config.lastLevelGuild == config.guild && config.lastLevel > 0 && level > config.lastLevel)
                            levelUpAt = Clock::now();
                        if (config.lastLevelGuild != config.guild || config.lastLevel != level) {
                            config.lastLevelGuild = config.guild;
                            config.lastLevel = level;
                            config.Save();
                        }
                    }
                    player = found;
                    problem.clear();
                    loadedAt = Clock::now();
                } else {
                    problem = error;
                }
                Finish();
            });
        }

        void Load() {
            loading = true;
            int now = turn;
            if (id) {
                LoadPlayer(now);
                return;
            }
            Detect([now](int found, std::string error) {
                if (now != turn)
                    return;
                if (!found) {
                    problem = error;
                    Finish();
                    return;
                }
                id = found;
                LoadPlayer(now);
            });
        }

        void Restart() {
            turn++;
            player.reset();
            problem.clear();
            levelUpAt = {};
            Load();
            if (listener)
                listener();
        }

        void Try(int attempt) {
            Refresh(false, [attempt]() {
                if (!player && attempt < 5)
                    After(5.0f * (attempt + 1), [attempt]() { Try(attempt + 1); });
            });
        }

        void Use(int found, std::function<void(bool, std::string)> done) {
            Api::GetPlayer(config.guild, found, [found, done](std::optional<Api::Player> who, std::string error) {
                if (!who) {
                    done(false, error);
                    return;
                }
                config.player = found;
                config.Save();
                id = found;
                Restart();
                done(true, "You are " + UI::Plain(who->name));
            });
        }
    }

    std::optional<Api::Player> const& Player() { return player; }
    std::string const& Problem() { return problem; }
    int Id() { return id; }
    Api::Guild& Guild() { return guild; }
    bool LevelUp() { return levelUpAt != Clock::time_point{} && Clock::now() - levelUpAt < std::chrono::minutes(2); }
    UnityEngine::Color Accent() { return player ? UI::Parse(player->color) : UnityEngine::Color(0.34f, 1.0f, 0.2f, 1.0f); }

    void SetListener(std::function<void()> changed) { listener = std::move(changed); }
    void Start() { Try(0); }

    void Refresh(bool force, std::function<void()> done) {
        if (!loading && !force && player && Clock::now() - loadedAt < std::chrono::minutes(1)) {
            if (done)
                done();
            return;
        }
        if (done)
            waiting.push_back(std::move(done));
        if (!loading)
            Load();
    }

    void SwitchGuild(Api::Guild const& next) {
        guild = next;
        Restart();
    }

    void Link(std::string text, std::function<void(bool, std::string)> done) {
        text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char c) { return std::isspace(c); }), text.end());
        std::smatch match;
        if (std::regex_search(text, match, std::regex(R"((?:workers\.dev|guildsaber\.com)/(?:#/)?players?/(\d{1,9}))", std::regex::icase))) {
            Use(std::stoi(match[1].str()), done);
            return;
        }
        std::string who;
        if (std::regex_search(text, match, std::regex(R"((?:beatleader\.[a-z]+|scoresaber\.com)/u/([A-Za-z0-9_-]{1,40}))", std::regex::icase)))
            who = match[1].str();
        else if (Digits(text))
            who = text;
        if (who.empty()) {
            done(false, "Paste a BeatLeader or ScoreSaber profile link");
            return;
        }
        auto finish = [done](int found, std::string error) {
            if (found)
                Use(found, done);
            else
                done(false, error.empty() ? "That profile is not on GuildSaber yet" : error);
        };
        auto ids = std::make_shared<std::vector<std::string>>();
        if (Digits(who)) {
            ids->push_back(who);
            ResolveAny(ids, finish);
            return;
        }
        Api::BeatLeaderMain(who, [ids, finish](std::optional<std::string> main, std::string) {
            if (main)
                Add(*ids, *main);
            if (ids->empty())
                finish(0, "BeatLeader does not know that profile");
            else
                ResolveFirst(ids, 0, finish);
        });
    }

    void FindAgain(std::function<void(bool, std::string)> done) {
        config.player = 0;
        config.Save();
        id = 0;
        waiting.push_back([done]() {
            if (player)
                done(true, "Found you: " + UI::Plain(player->name));
            else
                done(false, problem.empty() ? "Not found" : problem);
        });
        Restart();
    }
}
