#include "UI/Helpers.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "main.hpp"

#include "bsml/shared/BSML-Lite/Creation/Buttons.hpp"
#include "bsml/shared/BSML-Lite/Creation/Image.hpp"
#include "bsml/shared/BSML-Lite/Creation/Misc.hpp"
#include "bsml/shared/BSML-Lite/Creation/Text.hpp"
#include "bsml/shared/Helpers/utilities.hpp"

#include "TMPro/FontStyles.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/UI/ContentSizeFitter.hpp"
#include "UnityEngine/UI/LayoutElement.hpp"

using namespace UnityEngine;

namespace Board::UI {
    namespace {
        void Fill(RectTransform* rect) {
            rect->set_anchorMin({0, 0});
            rect->set_anchorMax({1, 1});
            rect->set_offsetMin({0, 0});
            rect->set_offsetMax({0, 0});
        }
        void Unfit(GameObject* object) {
            if (auto fitter = object->GetComponent<UnityEngine::UI::ContentSizeFitter*>())
                Object::Destroy(fitter);
            if (auto layout = object->GetComponent<UnityEngine::UI::LayoutElement*>())
                layout->set_ignoreLayout(true);
        }
        void Style(TMPro::TMP_Text* text, float size, Align align, bool wrap) {
            text->set_richText(true);
            text->set_alignment(align);
            text->set_fontSize(size);
            text->set_fontSizeMax(size);
            text->set_fontSizeMin(size * 0.6f);
            text->set_enableAutoSizing(true);
            text->set_enableWordWrapping(wrap);
            text->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
        }
    }

    RectTransform* Box(Transform* parent, char const* name, float x, float y, float w, float h) {
        auto rect = GameObject::New_ctor(name)->AddComponent<RectTransform*>();
        rect->SetParent(parent, false);
        rect->set_anchorMin({0, 1});
        rect->set_anchorMax({0, 1});
        rect->set_pivot({0, 1});
        rect->set_anchoredPosition({x, -y});
        rect->set_sizeDelta({w, h});
        return rect;
    }

    HMUI::CurvedTextMeshPro* Text(Transform* box, float size, Align align, bool wrap) {
        auto text = BSML::Lite::CreateText(box, "", TMPro::FontStyles::Normal, size);
        Fill(text->get_rectTransform());
        Style(text, size, align, wrap);
        text->set_raycastTarget(false); // or it would block what is under it
        return text;
    }

    BSML::ClickableText* Link(Transform* box, std::string const& value, float size, std::function<void()> onClick, Align align, std::string const& hint) {
        auto text = BSML::Lite::CreateClickableText(box, value, TMPro::FontStyles::Normal, size, {0, 0}, {0, 0}, [onClick]() { Guard("A press", onClick); });
        Fill(text->get_rectTransform());
        Style(text, size, align, false);
        if (!hint.empty())
            BSML::Lite::AddHoverHint(text->get_gameObject(), hint);
        return text;
    }

    UnityEngine::UI::Button* Button(Transform* box, std::string const& text, float size, std::function<void()> onClick, std::string const& hint) {
        auto button = BSML::Lite::CreateUIButton(box, text, Vector2(0, 0), Vector2(0, 0), [onClick]() { Guard("A press", onClick); });
        Unfit(button->get_gameObject());
        Fill(button->GetComponent<RectTransform*>());
        BSML::Lite::SetButtonTextSize(button, size);
        if (!hint.empty())
            BSML::Lite::AddHoverHint(button->get_gameObject(), hint);
        return button;
    }

    void Arrow(Transform* parent, char const* name, float x, std::function<void()> onClick) {
        auto box = Box(parent, name, 0, 0, 9, 20);
        box->set_anchorMin({0.5f, 0.5f});
        box->set_anchorMax({0.5f, 0.5f});
        box->set_pivot({0.5f, 0.5f});
        box->set_anchoredPosition({x, 0});
        auto held = std::make_shared<SafePtrUnity<UnityEngine::UI::Button>>();
        *held = Button(box, ">", 8, [held, onClick]() {
            // the dots show that the press arrived, even when the switch has to wait a moment
            BSML::Lite::SetButtonText(held->ptr(), "...");
            After(2.5f, [held]() { if (*held) BSML::Lite::SetButtonText(held->ptr(), ">"); });
            onClick();
        }, "Next leaderboard");
        box->SetAsLastSibling();
    }

    HMUI::ImageView* Image(Transform* box) {
        auto image = BSML::Lite::CreateImage(box, BSML::Utilities::ImageResources::GetWhitePixel(), {0, 0}, {0, 0});
        Unfit(image->get_gameObject());
        Fill(image->get_rectTransform());
        image->set_preserveAspect(true);
        image->set_raycastTarget(false);
        image->set_color(Color(0, 0, 0, 0));
        return image;
    }

    BSML::Backgroundable* Background(Transform* box) {
        auto background = box->get_gameObject()->AddComponent<BSML::Backgroundable*>();
        background->ApplyBackground("round-rect-panel");
        return background;
    }

    void Paint(BSML::Backgroundable* background, Color color, float alpha) {
        color.a = alpha;
        background->ApplyColor(color);
    }

    void Put(TMPro::TMP_Text* text, std::string const& value) {
        text->set_text(value);
        if (text->get_isActiveAndEnabled())
            text->ForceMeshUpdate(true, true);
    }

    void Tint(BSML::ClickableText* link, Color color) { link->set_defaultColor(color); }
    void On(Component* object, bool on) { object->get_gameObject()->SetActive(on); }

    Color Parse(std::string const& hex) {
        if (hex.size() != 7 || hex[0] != '#')
            return Muted;
        long value = std::strtol(hex.c_str() + 1, nullptr, 16);
        return Color(((value >> 16) & 255) / 255.0f, ((value >> 8) & 255) / 255.0f, (value & 255) / 255.0f, 1.0f);
    }

    Color Mix(Color a, Color b, float t) { return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }

    Color Readable(Color c) {
        auto linear = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        float light = 0.2126f * linear(c.r) + 0.7152f * linear(c.g) + 0.0722f * linear(c.b);
        return light < 0.18f ? Mix(c, White, 0.4f) : c;
    }

    std::string Plain(std::string const& text) {
        std::string out;
        for (char c : text)
            out += c == '<' ? std::string("<\u200B") : std::string(1, c);
        return out;
    }

    std::string Short(std::string const& text, size_t max) {
        size_t letters = 0, cut = 0;
        for (size_t i = 0; i < text.size(); i++) {
            if ((text[i] & 0xC0) == 0x80)
                continue; // inside a letter
            if (letters == max - 2)
                cut = i;
            if (letters++ == max) {
                while (cut > 0 && text[cut - 1] == ' ')
                    cut--;
                return text.substr(0, cut) + "..";
            }
        }
        return text;
    }

    std::string Number(double value) {
        auto digits = std::to_string(std::llround(value));
        for (int i = (int) digits.size() - 3; i > (digits[0] == '-' ? 1 : 0); i -= 3)
            digits.insert(i, ",");
        return digits;
    }

    std::string Fixed(double value, int decimals) {
        char buffer[64];
        snprintf(buffer, sizeof buffer, "%.*f", decimals, value);
        return buffer;
    }
}
