#include "Maps.hpp"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <thread>

#include "Zip.hpp"
#include "main.hpp"

#include "songcore/shared/SongCore.hpp"

#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/BeatmapDifficulty.hpp"
#include "GlobalNamespace/BeatmapLevel.hpp"
#include "GlobalNamespace/BeatmapLevelPack.hpp"
#include "GlobalNamespace/LevelCollectionNavigationController.hpp"
#include "GlobalNamespace/LevelCollectionTableView.hpp"
#include "GlobalNamespace/LevelCollectionViewController.hpp"
#include "GlobalNamespace/LevelFilteringNavigationController.hpp"
#include "GlobalNamespace/PlayerData.hpp"
#include "GlobalNamespace/PlayerDataModel.hpp"
#include "GlobalNamespace/SelectLevelCategoryViewController.hpp"
#include "HMUI/IconSegmentedControl.hpp"
#include "HMUI/SegmentedControl.hpp"
#include "System/Collections/Generic/IReadOnlyCollection_1.hpp"
#include "System/Collections/Generic/IReadOnlyList_1.hpp"
#include "UnityEngine/Resources.hpp"

using namespace GlobalNamespace;
using Category = SelectLevelCategoryViewController_LevelCategory;

namespace Board::Maps {
    namespace {
        BeatmapLevel* Level(std::string const& hash) {
            auto level = SongCore::API::Loading::GetLevelByHash(hash);
            if (level)
                return level;
            std::string upper = hash;
            std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return std::toupper(c); });
            return SongCore::API::Loading::GetLevelByHash(upper);
        }

        template <class T>
        T Active() {
            for (auto found : UnityEngine::Resources::FindObjectsOfTypeAll<T>())
                if (found && found->get_isActiveAndEnabled())
                    return found;
            return nullptr;
        }

        std::string FolderName(std::string const& key, std::string const& song) {
            std::string name = key + " (" + song + ")";
            std::string clean;
            for (char c : name)
                if ((unsigned char) c >= 32 && std::string("<>:\"/\\|?*").find(c) == std::string::npos)
                    clean += c;
            if (clean.size() > 120) { // file names have a length limit; do not cut a letter in half
                size_t end = 120;
                while (end > 0 && (clean[end] & 0xC0) == 0x80)
                    end--;
                clean.resize(end);
            }
            while (!clean.empty() && (clean.back() == ' ' || clean.back() == '.'))
                clean.pop_back();
            return clean;
        }

        // Shows Custom Levels. False when the list was already there.
        bool ShowCustomLevels(LevelFilteringNavigationController* filter) {
            bool changed = false;
            if (filter->get_selectedLevelCategory().value__ != Category::CustomSongs.value__) {
                auto categories = filter->_selectLevelCategoryViewController;
                auto icons = categories->_levelFilterCategoryIconSegmentedControl;
                auto infos = categories->_levelCategoryInfos;
                int at = -1;
                for (int i = 0; i < (int) infos.size(); i++)
                    if (infos[i]->levelCategory.value__ == Category::CustomSongs.value__)
                        at = i;
                if (at < 0)
                    return false;
                icons->SelectCellWithNumber(at);
                categories->LevelFilterCategoryIconSegmentedControlDidSelectCell(icons.unsafePtr(), at);
                changed = true;
            }
            BeatmapLevelPack* pack = SongCore::API::Loading::GetCustomLevelPack();
            if (pack && filter->get_selectedBeatmapLevelPack() != pack) {
                filter->SelectAnnotatedBeatmapLevelCollection(pack);
                changed = true;
            }
            return changed;
        }

        // Asking the list for a map that a search or filter hides can highlight a different one, so look first.
        bool Listed(LevelCollectionNavigationController* levels, StringW levelId) {
            auto shown = levels->_levelCollectionViewController->_levelCollectionTableView->_beatmapLevels;
            if (!shown)
                return false;
            auto counted = reinterpret_cast<System::Collections::Generic::IReadOnlyCollection_1<BeatmapLevel*>*>(shown);
            int count = counted->get_Count();
            for (int i = 0; i < count; i++)
                if (auto level = shown->get_Item(i); level && level->levelID == levelId)
                    return true;
            return false;
        }

        struct Jump {
            SafePtrUnity<LevelCollectionNavigationController> levels;
            std::string hash;
            std::function<void(bool, std::string)> done;
            int step = 0, steady = 0, picks = 0;
        };

        // The game, or a sorting mod, can redraw the list just after this and land on another map.
        // Keep checking until ours has stayed open for a moment.
        void Settle(std::shared_ptr<Jump> jump) {
            std::optional<std::pair<bool, std::string>> result;
            Guard("Opening a map", [&]() {
                result = std::pair{false, std::string("Could not open that map. You can find it in Custom Levels.")};
                if (!jump->levels || !jump->levels->get_isActiveAndEnabled()) { // left the song list while waiting
                    result = std::pair{false, std::string()};
                    return;
                }
                auto levels = jump->levels.ptr();
                auto level = Level(jump->hash);
                if (!level)
                    return;
                auto open = levels->get_beatmapLevel();
                if (jump->picks > 0 && open && open->levelID == level->levelID) {
                    if (++jump->steady >= 4) {
                        result = std::pair{true, std::string()};
                        return;
                    }
                } else {
                    jump->steady = 0;
                    if (++jump->picks > 5 || jump->step > 20) {
                        result = std::pair{false, std::string("The song list was busy. Press Go to map again.")};
                        return;
                    }
                    if (Listed(levels, level->levelID))
                        levels->SelectLevel(level);
                    // opens the song page even when the map is not in the visible list
                    levels->HandleLevelCollectionViewControllerDidSelectLevel(nullptr, level);
                }
                jump->step++;
                result.reset();
            });
            if (result)
                jump->done(result->first, result->second);
            else
                After(0.15f, [jump]() { Settle(jump); });
        }
    }

    bool Has(std::string const& hash) { return Level(hash) != nullptr; }

    void Install(Api::Pick const& pick, std::function<void(bool, std::string)> done) {
        Api::FindDownload(pick.hash, [pick, done](std::optional<Api::Download> found, std::string) {
            if (!found) {
                done(false, "BeatSaver is not answering. Try again.");
                return;
            }
            if (found->url.empty()) {
                done(false, "BeatSaver no longer has this version of the map");
                return;
            }
            Api::GetBytes(found->url, [pick, done, key = found->key](std::optional<std::vector<uint8_t>> bytes, std::string error) {
                if (!bytes) {
                    done(false, error);
                    return;
                }
                auto folder = SongCore::API::Loading::GetPreferredCustomLevelPath() / FolderName(key, pick.name);
                std::error_code unknown;
                if (std::filesystem::exists(folder, unknown)) // another version of this map: keep it, and put this one beside it
                    folder += " " + pick.hash.substr(0, 8);
                std::thread([pick, done, folder, bytes = std::move(*bytes)]() {
                    bool ok = false;
                    // unpacked next to its final place first, so a broken download never leaves half a map behind
                    auto temporary = folder.parent_path() / (".challenge-board-" + pick.hash);
                    Guard("Unpacking a map", [&]() {
                        std::error_code ignored;
                        std::filesystem::remove_all(temporary, ignored);
                        if (ExtractZip(bytes.data(), bytes.size(), temporary.string())) {
                            std::filesystem::remove_all(folder, ignored);
                            std::filesystem::rename(temporary, folder);
                            ok = true;
                        }
                    });
                    if (!ok) {
                        std::error_code ignored;
                        std::filesystem::remove_all(temporary, ignored);
                        Later([done]() { done(false, "That download did not work. Try again."); });
                        return;
                    }
                    Later([pick, done]() {
                        auto loaded = SongCore::API::Loading::RefreshSongs(false);
                        std::thread([pick, done, loaded]() {
                            if (loaded.valid())
                                loaded.wait();
                            // a refresh that was already running can have missed the new map, so check, and ask once more if so
                            After(0.5f, [pick, done]() {
                                if (Has(pick.hash)) {
                                    done(true, "");
                                    return;
                                }
                                SongCore::API::Loading::RefreshSongs(false);
                                After(5.0f, [pick, done]() {
                                    bool here = Has(pick.hash);
                                    done(here, here ? "" : "Downloaded, but the game has not loaded it yet. Refresh your songs to see it.");
                                });
                            });
                        }).detach();
                    });
                }).detach();
            });
        });
    }

    void Open(Api::Pick const& pick, std::function<void(bool, std::string)> done) {
        std::string problem = "Could not open that map. You can find it in Custom Levels.";
        auto jump = std::make_shared<Jump>();
        bool ready = false, wait = false;
        Guard("Finding the song list", [&]() {
            auto level = Level(pick.hash);
            if (!level) {
                problem = "That map is not loaded yet. Try again in a moment.";
                return;
            }
            auto levels = Active<LevelCollectionNavigationController*>();
            if (!levels) {
                problem = "Go back to the song list first";
                return;
            }
            jump->levels = levels;
            jump->hash = pick.hash;
            jump->done = done;

            // the song page opens on the difficulty you picked last, so make that the ranked one
            Guard("Choosing the difficulty", [&]() {
                char const* names[] = {"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};
                int difficulty = -1;
                for (int i = 0; i < 5; i++)
                    if (pick.diff == names[i])
                        difficulty = i;
                auto models = UnityEngine::Resources::FindObjectsOfTypeAll<PlayerDataModel*>();
                PlayerData* data = models.size() > 0 && models[0] ? models[0]->get_playerData() : nullptr;
                if (!data || difficulty < 0)
                    return;
                for (auto characteristic : UnityEngine::Resources::FindObjectsOfTypeAll<BeatmapCharacteristicSO*>())
                    if (characteristic && characteristic->get_serializedName() == pick.mode) {
                        data->SetLastSelectedBeatmapCharacteristic(characteristic);
                        data->SetLastSelectedBeatmapDifficulty(BeatmapDifficulty(difficulty));
                        break;
                    }
            });
            Guard("Showing Custom Levels", [&]() {
                if (auto filter = Active<LevelFilteringNavigationController*>())
                    wait = ShowCustomLevels(filter);
            });
            ready = true;
        });
        if (!ready)
            done(false, problem);
        else
            After(wait ? 0.3f : 0.0f, [jump]() { Settle(jump); });
    }
}
