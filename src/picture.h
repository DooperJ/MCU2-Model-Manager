#pragma once

#include "ui/canvas.h"

#include <list>
#include <string>
#include <vector>

namespace models {

struct Picture {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;
    bool ok() const { return w > 0; }
};
// A JPEG, no larger than needed to fill w x h. Not ok() if it is damaged or much too large.
Picture load_jpeg(const std::string& path, int w, int h);

// Puts it into the rectangle, whole and centred; rounds the rectangle's corners.
void draw_picture(carplay::Canvas& c, const Picture& p, const carplay::RectF& to, float radius, const carplay::RectF& clip);

class PictureCache {
public:
    // Unpacked and at most this size. Only for the page's thread.
    const Picture& get(const std::string& path, int w, int h);
private:
    struct Item { std::string key; Picture picture; };
    std::list<Item> items_; // last used first
};

} // namespace models
