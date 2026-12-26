#include "Playlists.hpp"

#include <dlfcn.h>

#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>

#include "Maps.hpp"
#include "main.hpp"

#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"

namespace Board::Playlists {
    namespace {
        constexpr char const* Folder = "/sdcard/ModData/com.beatgames.beatsaber/Mods/PlaylistManager/Playlists/";

        std::string FileFor(std::string const& guild, std::string const& cat, Api::Level const& level, bool unpassed) {
            std::string name;
            for (unsigned char c : guild + " " + cat + " " + level.name + (unpassed ? " not passed" : "")) {
                if (c < 128 && std::isalnum(c))
                    name += (char) std::tolower(c);
                else if (!name.empty() && name.back() != '-')
                    name += '-';
            }
            while (!name.empty() && name.back() == '-')
                name.pop_back();
            return Folder + name + ".bplist";
        }

        // PlaylistManager is optional, so its library is looked up by name.
        void* Core(char const* name) {
            for (auto library : {"libplaylistcore.so", "libPlaylistCore.so"})
                if (void* handle = dlopen(library, RTLD_NOW | RTLD_NOLOAD))
                    if (void* found = dlsym(handle, name))
                        return found;
            return dlsym(RTLD_DEFAULT, name);
        }

        bool Refresh(std::vector<std::string> const& files) {
            auto reload = (void (*)(bool)) Core("_ZN12PlaylistCore15ReloadPlaylistsEb");
            if (!reload)
                return false;
            Guard("Reloading the playlists", [&]() {
                // a playlist that changed has to be read again instead of kept from before
                auto get = (void* (*)(std::string const&)) Core("_ZN12PlaylistCore11GetPlaylistERKNSt6__ndk112basic_stringIcNS0_11char_traitsIcEENS0_9allocatorIcEEEE");
                auto mark = (void (*)(void*)) Core("_ZN12PlaylistCore21MarkPlaylistForReloadEPNS_8PlaylistE");
                if (get && mark)
                    for (auto const& file : files)
                        if (auto known = get(file))
                            mark(known);
                reload(false);
            });
            return true;
        }

        // The maps in it, or an error. Playlists without maps are not saved.
        std::set<std::string> Write(std::string const& text, std::string const& file) {
            std::set<std::string> songs;
            rapidjson::Document d;
            d.Parse(text.c_str());
            if (d.HasParseError() || !d.IsObject())
                throw std::runtime_error("That is not a playlist");
            if (d.HasMember("songs") && d["songs"].IsArray())
                for (auto const& song : d["songs"].GetArray())
                    if (song.IsObject() && song.HasMember("hash") && song["hash"].IsString())
                        songs.insert(song["hash"].GetString());
            if (songs.empty())
                return songs;
            std::filesystem::create_directories(Folder);
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << text;
            out.close();
            if (!out)
                throw std::runtime_error("Could not write to the playlist folder");
            return songs;
        }

        struct Job {
            int guildId;
            std::string guild, cat;
            std::vector<Api::Level> levels;
            std::function<bool(int)> step;
            std::function<void(std::string)> done;
            std::vector<std::string> files;
            size_t at = 0;
            int saved = 0, inARow = 0;
        };

        void Next(std::shared_ptr<Job> job) {
            if (job->at >= job->levels.size() || job->inARow >= 3 || !job->step((int) job->at + 1)) {
                bool seen = job->saved > 0 && Refresh(job->files); // once at the end, because it reads the whole folder
                auto saved = std::to_string(job->saved);
                if (job->saved == 0)
                    job->done("Could not get the playlists. Try again.");
                else if (job->saved < (int) job->levels.size())
                    job->done("Saved " + saved + " of " + std::to_string(job->levels.size()) + ". Press Get all for the rest.");
                else
                    job->done(seen ? "Saved all " + saved + " playlists" : "Saved all " + saved + ". Install PlaylistManager to see them.");
                return;
            }
            auto level = job->levels[job->at++];
            Api::GetPlaylist(job->guildId, level.id, 0, [job, level](std::optional<std::string> text, std::string) {
                bool ok = false;
                if (text)
                    Guard("Saving a playlist", [&]() {
                        auto file = FileFor(job->guild, job->cat, level, false);
                        Write(*text, file);
                        job->files.push_back(file);
                        ok = true;
                    });
                job->saved += ok;
                job->inARow = ok ? 0 : job->inARow + 1;
                Next(job);
            });
        }
    }

    bool Has(std::string const& guild, std::string const& cat, Api::Level const& level, bool unpassed) {
        std::error_code error;
        return std::filesystem::exists(FileFor(guild, cat, level, unpassed), error);
    }

    void Save(int guildId, std::string const& guild, std::string const& cat, Api::Level const& level, int unpassedBy, std::function<void(std::string)> done) {
        auto file = FileFor(guild, cat, level, unpassedBy > 0);
        Api::GetPlaylist(guildId, level.id, unpassedBy, [file, level, unpassedBy, done](std::optional<std::string> text, std::string error) {
            std::string say = text ? "Could not save that playlist" : error;
            if (text)
                Guard("Saving a playlist", [&]() {
                    auto songs = Write(*text, file);
                    if (songs.empty()) {
                        say = unpassedBy > 0 ? "You have passed every " + level.name + " map" : level.name + " has no maps yet";
                        return;
                    }
                    if (!Refresh({file})) {
                        say = "Saved " + level.name + ". Install PlaylistManager to see it.";
                        return;
                    }
                    int missing = 0;
                    for (auto const& hash : songs)
                        missing += !Maps::Has(hash);
                    say = missing == 0 ? "Saved " + level.name + ", you have all " + std::to_string(songs.size()) + " maps"
                                       : "Saved " + level.name + ", " + std::to_string(missing) + " of " + std::to_string(songs.size()) + " maps to download";
                });
            done(say);
        });
    }

    void SaveAll(int guildId, std::string const& guild, std::string const& cat, std::vector<Api::Level> const& levels, std::function<bool(int)> step, std::function<void(std::string)> done) {
        auto job = std::make_shared<Job>();
        job->guildId = guildId; job->guild = guild; job->cat = cat; job->levels = levels; job->step = std::move(step); job->done = std::move(done);
        Next(job);
    }
}
