// What the displays of both plugins have in common: colours, scaling, mouse handling and controls.
//
// A display is laid out in design units (DISTRHO_UI_DEFAULT_WIDTH x DISTRHO_UI_DEFAULT_HEIGHT) and
// scaled to the window. fW and fH are the window's size in those units, so a layout can use any extra.
#pragma once
#include "DistrhoUI.hpp"
#include "Fonts.hpp"
#include <algorithm>
#include <cmath>
#include <string>

START_NAMESPACE_DISTRHO

constexpr float kDesignW = DISTRHO_UI_DEFAULT_WIDTH, kDesignH = DISTRHO_UI_DEFAULT_HEIGHT;
constexpr float kMargin = 24.f;
constexpr float kHeaderY = 30.f;            // the middle of the header, which ends at kHeaderEnd
constexpr float kHeaderEnd = 60.f;

// The greys are the same in both plugins. Each has its own accent.
constexpr uint32_t kBackground = 0x1B1D22, kPanel = 0x111317, kCard = 0x25282F, kCardHover = 0x2D3139;
constexpr uint32_t kField = 0x2B2F37, kHover = 0x3A3F49, kTrack = 0x434854, kLine = 0x2A2E36, kBarLine = 0x565D6A;
constexpr uint32_t kText = 0xECEEF1, kSoft = 0xC9CED6, kMuted = 0xA9AFBA, kGrey = 0x7D8492;
constexpr uint32_t kOnAccent = 0x16181B;

inline Color rgb(uint32_t c) { return Color(int(c >> 16 & 255), int(c >> 8 & 255), int(c & 255)); }

struct Rect {
    float x, y, w, h;
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    float right() const { return x + w; }
};

enum Side { kLeft, kCentre, kRight };
enum Direction { kPointLeft, kPointRight, kPointUp, kPointDown };

class PluginWindow : public UI {
protected:
    explicit PluginWindow(uint32_t accent) : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT), fAccent(accent)
    {
        fRegular = createFontFromMemory("regular", kFontRegular, sizeof(kFontRegular), false);
        fBold = createFontFromMemory("bold", kFontBold, sizeof(kFontBold), false);

        const double scale = getScaleFactor();
        setGeometryConstraints(uint(kDesignW * 0.6 * scale), uint(kDesignH * 0.6 * scale), false);
        if (d_isNotEqual(scale, 1.0))
            setSize(uint(kDesignW * scale), uint(kDesignH * scale));
        updateLayout();
    }

    virtual void draw() = 0;                         // in design units, on a cleared window
    virtual bool dragging() const = 0;               // a control is being dragged, so nothing else reacts

    void onResize(const ResizeEvent& ev) override
    {
        UI::onResize(ev);
        updateLayout();
    }

    void onNanoDisplay() override
    {
        beginPath();
        rect(0, 0, float(getWidth()), float(getHeight()));
        fillColor(rgb(kBackground));
        fill();

        save();
        scale(fScale, fScale);
        draw();
        restore();
    }

    // ---- Mouse

    void trackMouse(const Point<double>& pos)
    {
        fMx = float(pos.getX()) / fScale;
        fMy = float(pos.getY()) / fScale;
    }

    bool over(const Rect& r) const { return r.has(fMx, fMy); }
    bool hot(const Rect& r) const { return !dragging() && over(r); }

    // Call once for each press
    bool isDoubleClick(uint time)
    {
        const bool twice = fClicked && time - fClickTime < 350 && std::abs(fMx - fClickX) < 5 && std::abs(fMy - fClickY) < 5;
        fClicked = !twice;
        fClickTime = time;
        fClickX = fMx;
        fClickY = fMy;
        return twice;
    }

    int scrollSteps(const ScrollEvent& ev)           // whole steps: trackpads send fractions of one
    {
        fScroll += float(ev.delta.getY());
        const int steps = int(fScroll);
        fScroll -= float(steps);
        return steps;
    }

    void showCursor(MouseCursor cursor)
    {
        if (cursor == fCursor)
            return;
        fCursor = cursor;
        setCursor(cursor);
    }

    // The choice under the mouse in a row of `count`, or -1
    int choiceAt(const Rect& r, int count) const
    {
        return over(r) ? std::clamp(int((fMx - r.x) / r.w * float(count)), 0, count - 1) : -1;
    }

    // ---- Shapes and text

    void box(const Rect& r, float radius, uint32_t colour, float alpha = 1.f)
    {
        beginPath();
        if (radius > 0)
            roundedRect(r.x, r.y, r.w, r.h, std::min(radius, std::min(r.w, r.h) / 2));
        else
            rect(r.x, r.y, r.w, r.h);
        fillColor(Color(rgb(colour), alpha));
        fill();
    }

    void dot(float x, float y, float radius, uint32_t colour)
    {
        beginPath();
        circle(x, y, radius);
        fillColor(rgb(colour));
        fill();
    }

    void strokePath(uint32_t colour, float width)
    {
        strokeColor(rgb(colour));
        strokeWidth(width);
        lineCap(ROUND);
        lineJoin(ROUND);
        stroke();
    }

    // Text centred on height y, made smaller if it is wider than maxWidth. Returns its width.
    float label(bool bold, float size, uint32_t colour, const std::string& str, float x, float y, Side side,
                float maxWidth)
    {
        if (str.empty())
            return 0;
        constexpr float kLineHeight = 1.362f;        // NanoVG sizes fonts by line height, not by em
        fontFaceId(bold ? fBold : fRegular);
        textAlign(ALIGN_LEFT | ALIGN_BASELINE);
        Rectangle<float> bounds;
        fontSize(size * kLineHeight);
        float width = textBounds(0, 0, str.c_str(), nullptr, bounds);
        if (width > maxWidth) {
            size = std::max(size * maxWidth / width, 7.f);
            fontSize(size * kLineHeight);
            width = textBounds(0, 0, str.c_str(), nullptr, bounds);
        }
        fillColor(rgb(colour));
        text(x - width * (side == kLeft ? 0.f : side == kCentre ? 0.5f : 1.f), y + size * 0.357f, str.c_str());
        return width;
    }

    void chevron(float x, float y, Direction to, uint32_t colour)
    {
        const float d = to == kPointLeft || to == kPointUp ? -2.5f : 2.5f;
        beginPath();
        if (to == kPointLeft || to == kPointRight) {
            moveTo(x - d, y - 5);
            lineTo(x + d, y);
            lineTo(x - d, y + 5);
        } else {
            moveTo(x - 5, y - d);
            lineTo(x, y + d);
            lineTo(x + 5, y - d);
        }
        strokePath(colour, 2);
    }

    // ---- Controls

    // The name of a control, above it
    float caption(const char* str, const Rect& r) { return label(false, 12.5f, kMuted, str, r.x, r.y - 16, kLeft, 160); }

    void arrowButton(const Rect& r, Direction to, uint32_t colour, uint32_t hotColour)
    {
        box(r, 6, hot(r) ? hotColour : colour);
        chevron(r.cx(), r.cy(), to, kText);
    }

    // A row of choices with one picked out
    void segments(const Rect& r, const char* const* names, int count, int selected, uint32_t colour, uint32_t textColour)
    {
        box(r, 7, kField);
        const float w = (r.w - 4) / float(count);
        const int under = dragging() ? -1 : choiceAt(r, count);
        for (int i = 0; i < count; ++i) {
            const Rect s = {r.x + 2 + float(i) * w, r.y + 2, w, r.h - 4};
            if (i == selected)
                box(s, 5, colour);
            else if (i == under)
                box(s, 5, kHover);
            label(i == selected, 13, i == selected ? textColour : kSoft, names[i], s.cx(), s.cy(), kCentre, w - 8);
        }
    }

    // A name with a switch at the right-hand end
    void toggle(const Rect& r, const char* name, bool on)
    {
        label(false, 13, on ? kText : kSoft, name, r.x, r.cy(), kLeft, r.w - 46);
        const Rect sw = {r.right() - 40, r.cy() - 11, 40, 22};
        box(sw, 11, on ? fAccent : hot(r) ? kGrey : kTrack);
        dot(on ? sw.right() - 11 : sw.x + 11, sw.cy(), 8.5f, on ? kOnAccent : kText);
    }

    // The line inside a slider's area, which its handle moves along
    static Rect sliderTrack(const Rect& r) { return {r.x + 8, r.cy() - 2, r.w - 16, 4}; }

    // A slider with its name and value above. `part` is from 0 to 1. Grey unless active.
    void slider(const Rect& r, const char* name, const std::string& value, float part, bool held, bool active)
    {
        const Rect t = sliderTrack(r);
        const float width = caption(name, r), x = t.x + part * t.w;
        label(false, 12.5f, active ? kText : kSoft, value, r.x + width + 8, r.y - 16, kLeft, 50);
        const bool large = held || hot(r);
        box({t.x - 2, t.y, t.w + 4, t.h}, 2, kTrack);
        box({t.x - 2, t.y, x - t.x + 2, t.h}, 2, active ? fAccent : kGrey);
        dot(x, r.cy(), large ? 11.f : 10.f, kBackground);
        dot(x, r.cy(), large ? 9.f : 8.f, active ? 0xFFFFFF : kSoft);
    }

    float fW = kDesignW, fH = kDesignH;              // the window in design units
    float fMx = -1, fMy = -1;                        // the mouse in design units

private:
    void updateLayout()
    {
        fScale = std::max(0.2f, std::min(float(getWidth()) / kDesignW, float(getHeight()) / kDesignH));
        fW = float(getWidth()) / fScale;
        fH = float(getHeight()) / fScale;
    }

    const uint32_t fAccent;
    int fRegular = -1, fBold = -1;
    float fScale = 1;
    float fScroll = 0;
    bool fClicked = false;
    uint fClickTime = 0;
    float fClickX = 0, fClickY = 0;
    MouseCursor fCursor = kMouseCursorArrow;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginWindow)
};

END_NAMESPACE_DISTRHO
