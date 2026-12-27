#pragma once

// Every element is placed by hand (x, y from the top left corner, width, height), so no layout group can resize it.
// Based on the helpers of the Quest port of Hitbloq, see NOTICE.md.

#include <functional>
#include <string>

#include "HMUI/CurvedTextMeshPro.hpp"
#include "HMUI/ImageView.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/UI/Button.hpp"
#include "bsml/shared/BSML/Components/Backgroundable.hpp"
#include "bsml/shared/BSML/Components/ClickableText.hpp"

namespace Board::UI {
    using Align = TMPro::TextAlignmentOptions;
    inline constexpr UnityEngine::Color Muted{0.6f, 0.64f, 0.73f, 1.0f};
    inline constexpr UnityEngine::Color White{1, 1, 1, 1};
    inline constexpr UnityEngine::Color Soft{0.88f, 0.9f, 0.95f, 1.0f};
    inline constexpr UnityEngine::Color Dim{1, 1, 1, 0.25f};

    UnityEngine::RectTransform* Box(UnityEngine::Transform* parent, char const* name, float x, float y, float w, float h);
    HMUI::CurvedTextMeshPro* Text(UnityEngine::Transform* box, float size, Align align = Align::Left, bool wrap = false);
    BSML::ClickableText* Link(UnityEngine::Transform* box, std::string const& text, float size, std::function<void()> onClick, Align align = Align::Left, std::string const& hint = "");
    UnityEngine::UI::Button* Button(UnityEngine::Transform* box, std::string const& text, float size, std::function<void()> onClick, std::string const& hint = "");
    // The big arrow that turns to the next leaderboard. x is measured from the middle of the screen.
    // The pointer passes straight through anything outside a leaderboard's own rectangle (about 43 to each side), so stay inside it.
    inline constexpr float ArrowX = 37.5f;
    void Arrow(UnityEngine::Transform* parent, char const* name, float x, std::function<void()> onClick);
    HMUI::ImageView* Image(UnityEngine::Transform* box);
    BSML::Backgroundable* Background(UnityEngine::Transform* box);
    void Paint(BSML::Backgroundable* background, UnityEngine::Color color, float alpha);

    // Sets text and redraws it straight away
    void Put(TMPro::TMP_Text* text, std::string const& value);
    void Tint(BSML::ClickableText* link, UnityEngine::Color color);
    void On(UnityEngine::Component* object, bool on);

    UnityEngine::Color Parse(std::string const& hex);
    UnityEngine::Color Mix(UnityEngine::Color a, UnityEngine::Color b, float t);
    // Lifts very dark level colours so they stay readable as text
    UnityEngine::Color Readable(UnityEngine::Color color);
    // Names are typed by other people, so stop them from adding text formatting
    std::string Plain(std::string const& text);
    std::string Short(std::string const& text, size_t max);
    std::string Number(double value);
    std::string Fixed(double value, int decimals);
}
