#pragma once

#include <string>

#include "HMUI/ImageView.hpp"

// Player pictures, level badges, guild logos and covers. Rows are reused, so a late picture
// only lands on an image that still wants it.
namespace Board::Pictures {
    // An empty address clears the image. round is the corner size as a share of the picture (0.5 is a circle).
    void Show(HMUI::ImageView* image, std::string const& url, float round = 0);
    // Forgets the images of a screen that is gone. Pictures stay in memory.
    void Forget();

    std::string Face(int player);
    std::string Badge(int level);
    std::string Logo(int guild);
    std::string Cover(std::string const& hash);
}
