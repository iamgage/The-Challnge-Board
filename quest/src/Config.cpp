#include "Config.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

#include "main.hpp"

#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/writer.h"

namespace Board {
    Config config;

    static constexpr char const* Folder = "/sdcard/ModData/com.beatgames.beatsaber/Configs";
    static std::string File() { return std::string(Folder) + "/challenge-board.json"; }

    void Config::Load() {
        std::ifstream in(File());
        if (!in)
            return;
        std::stringstream text;
        text << in.rdbuf();
        rapidjson::Document d;
        d.Parse(text.str().c_str());
        if (d.HasParseError() || !d.IsObject())
            return;
        auto number = [&](char const* key, int& to) {
            if (d.HasMember(key) && d[key].IsInt())
                to = d[key].GetInt();
        };
        if (d.HasMember("show") && d["show"].IsBool())
            show = d["show"].GetBool();
        number("guild", guild);
        number("player", player);
        number("lastLevel", lastLevel);
        number("lastLevelGuild", lastLevelGuild);
        skipped.clear();
        if (d.HasMember("skipped") && d["skipped"].IsArray())
            for (auto const& id : d["skipped"].GetArray())
                if (id.IsInt())
                    skipped.push_back(id.GetInt());
    }

    void Config::Save() const {
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> w(buffer);
        w.StartObject();
        w.Key("show"); w.Bool(show);
        w.Key("guild"); w.Int(guild);
        w.Key("player"); w.Int(player);
        w.Key("lastLevel"); w.Int(lastLevel);
        w.Key("lastLevelGuild"); w.Int(lastLevelGuild);
        w.Key("skipped"); w.StartArray();
        for (int id : skipped)
            w.Int(id);
        w.EndArray();
        w.EndObject();
        std::error_code error;
        std::filesystem::create_directories(Folder, error);
        std::ofstream out(File(), std::ios::trunc);
        out << buffer.GetString();
        if (!out)
            logger.warn("Could not save the settings");
    }
}
