#include "Pictures.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <list>
#include <map>
#include <set>

#include "Api.hpp"
#include "Config.hpp"
#include "main.hpp"

#include "bsml/shared/Helpers/utilities.hpp"

#include "UnityEngine/Color.hpp"
#include "UnityEngine/Color32.hpp"
#include "UnityEngine/FilterMode.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/TextureFormat.hpp"
#include "UnityEngine/TextureWrapMode.hpp"

using namespace UnityEngine;

namespace Board::Pictures {
    namespace {
        constexpr int AtOnce = 6;
        constexpr size_t Keep = 200, MaxBytes = 4 << 20;

        struct Wanted { std::string url; float round; };
        struct Slot { SafePtrUnity<HMUI::ImageView> image; std::string url; };
        std::map<HMUI::ImageView*, Slot> slots;
        std::map<std::string, SafePtrUnity<Sprite>> cache;
        std::list<std::string> order; // oldest first
        std::set<std::string> busy;
        std::deque<Wanted> queue;
        int running = 0;

        Sprite* Make(std::vector<uint8_t> bytes, float round) {
            auto raw = BSML::Utilities::LoadTextureRaw(ArrayW<uint8_t>(bytes));
            if (!raw)
                return nullptr;
            int w = raw->get_width(), h = raw->get_height();
            auto pixels = raw->GetPixels32();
            Object::Destroy(raw);
            if (round > 0) {
                float r = std::min(w, h) * round;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        float dx = std::max({r - x - 0.5f, x + 0.5f - (w - r), 0.0f});
                        float dy = std::max({r - y - 0.5f, y + 0.5f - (h - r), 0.0f});
                        if (dx <= 0 || dy <= 0)
                            continue;
                        float cover = std::clamp(r - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
                        auto& alpha = reinterpret_cast<uint8_t*>(&pixels[y * w + x])[3]; // red, green, blue, alpha
                        alpha = (uint8_t) (alpha * cover);
                    }
            }
            auto texture = Texture2D::New_ctor(w, h, TextureFormat::RGBA32, true);
            texture->set_wrapMode(TextureWrapMode::Clamp);
            texture->set_filterMode(FilterMode::Trilinear);
            texture->SetPixels32(pixels);
            texture->Apply(true, true);
            return BSML::Utilities::LoadSpriteFromTexture(texture);
        }

        void Paint(HMUI::ImageView* image, Sprite* sprite) {
            if (sprite)
                image->set_sprite(sprite);
            image->set_color(sprite ? Color(1, 1, 1, 1) : Color(0, 0, 0, 0));
        }

        void Trim() {
            for (auto it = order.begin(); it != order.end() && cache.size() > Keep;) {
                bool shown = std::any_of(slots.begin(), slots.end(), [&](auto const& slot) { return slot.second.url == *it; });
                if (shown) {
                    ++it;
                    continue;
                }
                if (auto& old = cache[*it]; old) {
                    Object::Destroy(old->get_texture());
                    Object::Destroy(old.ptr());
                }
                cache.erase(*it);
                it = order.erase(it);
            }
        }

        void Pump() {
            while (running < AtOnce && !queue.empty()) {
                auto next = queue.front();
                queue.pop_front();
                running++;
                Api::GetBytes(next.url, [next](std::optional<std::vector<uint8_t>> bytes, std::string) {
                    running--;
                    busy.erase(next.url);
                    Guard("Reading a picture", [&]() {
                        if (!bytes || bytes->empty() || bytes->size() > MaxBytes)
                            return;
                        auto sprite = Make(std::move(*bytes), next.round);
                        if (!sprite)
                            return;
                        cache[next.url] = sprite;
                        order.remove(next.url);
                        order.push_back(next.url);
                        for (auto& [_, slot] : slots) // the screen can be gone by now
                            if (slot.url == next.url && slot.image)
                                Paint(slot.image.ptr(), sprite);
                        Trim();
                    });
                    Pump();
                });
            }
        }
    }

    void Show(HMUI::ImageView* image, std::string const& url, float round) {
        if (!image)
            return;
        auto known = url.empty() ? cache.end() : cache.find(url);
        bool have = known != cache.end() && known->second;
        auto& slot = slots[image];
        if (!slot.image)
            slot.image = image;
        slot.url = url;
        Paint(image, have ? known->second.ptr() : nullptr);
        if (url.empty() || have || !busy.insert(url).second)
            return;
        queue.push_back({url, round});
        Pump();
    }

    void Forget() { slots.clear(); }

    std::string Face(int player) { return std::string(Api::Site) + "/pfp/" + std::to_string(player); }
    std::string Badge(int level) { return level > 0 ? std::string(Api::Site) + "/badge/" + std::to_string(level) + "?png&g=" + std::to_string(config.guild) : ""; }
    std::string Logo(int guild) { return std::string(Api::Site) + "/logo/" + std::to_string(guild) + "?png"; }
    std::string Cover(std::string const& hash) {
        std::string lower = hash;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
        return "https://cdn.beatsaver.com/" + lower + ".jpg";
    }
}
