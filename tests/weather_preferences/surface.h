// Recording UI in place of the external drawing and logging dependencies.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#define LOGE(...) ((void)0)
#define LOGI(...) ((void)0)
namespace carplay {
inline uint64_t now_ms() { return 1; }
inline void set_log_limit(int) {}
struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    float cx() const { return x + w/2; }
    float cy() const { return y + h/2; }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float a,float b) const { return a >= x && a < right() && b >= y && b < bottom(); }
    RectF inset(float n) const { return {x + n, y + n, w - 2*n, h - 2*n}; }
};
struct Color { constexpr Color alpha(float) const { return {}; } };
constexpr Color rgb(int, float = 1) { return {}; }
struct Font {
    bool load(const std::string&) { return true; }
    float measure(const std::string& t,float size,bool = false) const { return t.size() * size / 3; }
    std::string fit(const std::string& t,float,float,bool = false) const { return t; }
};
struct Canvas {
    enum class Align { Center };
    std::vector<std::string> labels;
    void text(Font&,const std::string& t,float,float,float,Color,bool = false,Align = Align::Center) { labels.push_back(t); }
    void resize(int,int) {}
    void backdrop(Color,Color,float,float,float,Color) {}
    void round_rect(RectF,float,Color,Color = {}) {}
    void round_rect_stroke(RectF,float,float,Color) {}
    void set_clip(RectF) {}
    void reset_clip() {}
    void circle(float,float,float,Color) {}
    void line(float,float,float,float,float,Color) {}
};
namespace theme {
inline constexpr Color kAccent{}, kAccentFrom{}, kAccentTo{}, kAmber{}, kBackBottom{}, kBackTop{}, kButton{},
    kGreen{}, kLine{}, kPanel{}, kRaised{}, kRaisedPressed{}, kRed{}, kText{}, kTextDim{}, kTextOff{}, kTile{}, kTileInset{}, kTilePressed{};
inline void chosen(Canvas&,RectF,float,float) {}
inline void toggle(Canvas&,RectF,bool) {}
}
}
