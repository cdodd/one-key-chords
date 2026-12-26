// The display. Extra width or height goes to the keys and the map.
#include "ChordNames.hpp"
#include "ChordPlugin.hpp"
#include "NoteNames.hpp"
#include "Window.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

START_NAMESPACE_DISTRHO

namespace {

constexpr uint32_t kAccent = 0xFF7A33, kAccentTop = 0xFF8E50, kLitColumn = 0x4A3328;
constexpr uint32_t kKeyLabel = 0x5A5E66, kMiniKey = 0x6A6E77;

const char* const kViewNames[2] = {"Keys", "Map"};
const char* const kVoiceNames[2] = {"Poly", "Mono"};
const char* const kVelocityNames[2] = {"Played", "Fixed"};

bool isBlack(int k) { return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

}  // namespace

class ChordUI : public PluginWindow {
public:
    ChordUI()
        : PluginWindow(kAccent),
          fEngine(static_cast<ChordPlugin*>(getPluginInstancePointer())->engine)
    {
        fValues[kParamChordSet] = 1;
        fValues[kParamEnabled] = 1;
        fValues[kParamVelocity] = 100;
    }

    ~ChordUI() override { fEngine.pressKey(-1); }

protected:
    // ---- Host events

    void parameterChanged(uint32_t index, float value) override
    {
        if (index >= kParamCount)
            return;
        fValues[index] = int(std::lround(value));
        repaint();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, kStateView) == 0) {
            fMap = std::strcmp(value, "map") == 0;
            repaint();
        }
    }

    void uiIdle() override
    {
        fEngine.uiTick();

        // Redraw only when something on show has changed
        Snapshot now;
        now.keys = fEngine.keysDown();
        now.last = fEngine.lastChord();
        for (int n = kMiniLow; n <= kMiniHigh; ++n)
            now.sounding[n - kMiniLow] = fEngine.sounding(n);
        if (now.keys != fShown.keys || now.last.key != fShown.last.key || now.last.set != fShown.last.set
            || now.last.transpose != fShown.last.transpose
            || !std::equal(now.last.notes, now.last.notes + kMaxChordNotes, fShown.last.notes)
            || !std::equal(now.sounding, now.sounding + kMiniCount, fShown.sounding)) {
            fShown = now;
            repaint();
        }
    }

    // ---- Mouse

    bool onMouse(const MouseEvent& ev) override
    {
        if (ev.button != kMouseButtonLeft)
            return false;
        trackMouse(ev.pos);
        if (!ev.press) {
            if (fDrag == kDragVelocity)
                editParameter(kParamVelocity, false);
            fDrag = kDragNone;
            fEngine.pressKey(-1);
            updateCursor();
            repaint();
            return true;
        }
        const bool doubleClick = isDoubleClick(ev.time);
        press(doubleClick);
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        trackMouse(ev.pos);
        if (fDrag == kDragKeys)
            fEngine.pressKey(keyAt());               // drag across keys to play them
        else if (fDrag == kDragVelocity)
            dragVelocity();
        updateCursor();
        repaint();
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        trackMouse(ev.pos);
        const int steps = scrollSteps(ev);
        if (steps == 0)
            return true;
        if (fPopup == kPopupNone || fPopup == kPopupSets) {
            if (over(titleArea()))
                changeSet(set() - steps);
        }
        if (fPopup == kPopupNone) {
            if (over(transposeBox()))
                change(kParamTranspose, std::clamp(value(kParamTranspose) + steps, -12, 12));
            else if (over(velocitySlider()))
                changeVelocity(value(kParamVelocity) + steps);
        }
        return true;
    }

    // ---- Drawing

    bool dragging() const override { return fDrag != kDragNone; }

    void draw() override
    {
        drawHeader();
        if (fPopup == kPopupSets) {
            drawSetPicker();
        } else {
            if (fMap) {
                drawMap();
                drawMapReadout();
            } else {
                drawKeys();
                drawReadout();
                drawMiniKeyboard();
            }
            drawFooter();
            if (fPopup == kPopupChannel)
                drawChannelMenu();
        }
    }

private:
    static constexpr int kMiniLow = 24, kMiniHigh = 100, kMiniCount = kMiniHigh - kMiniLow + 1;    // C1 to E7
    static constexpr int kMiniWhites = 45;

    enum Popup { kPopupNone, kPopupSets, kPopupChannel };
    enum Drag { kDragNone, kDragKeys, kDragVelocity };

    struct Snapshot {
        uint32_t keys = 0;
        Engine::LastChord last;
        bool sounding[kMiniCount] = {};
    };

    // ---- Values

    int value(ParameterId id) const { return fValues[id]; }
    int set() const { return std::clamp(value(kParamChordSet) - 1, 0, kNumSets - 1); }
    bool chordMode() const { return value(kParamEnabled) != 0; }
    bool lit(int key) const { return (fShown.keys >> key & 1) && fShown.last.set == set(); }

    void change(ParameterId id, int v)
    {
        if (v == fValues[id])
            return;
        const bool inGesture = id == kParamVelocity && fDrag == kDragVelocity;
        fValues[id] = v;
        if (!inGesture)
            editParameter(id, true);
        setParameterValue(id, float(v));
        if (!inGesture)
            editParameter(id, false);
        repaint();
    }

    void changeSet(int index) { change(kParamChordSet, (index % kNumSets + kNumSets) % kNumSets + 1); }

    void changeVelocity(int v)
    {
        change(kParamVelocityMode, 1);
        change(kParamVelocity, std::clamp(v, 1, 127));
    }

    void dragVelocity() { changeVelocity(int(std::lround(fMx - fDragOffset - sliderTrack(velocitySlider()).x)) + 1); }

    // A sideways arrow over the velocity slider shows that it can be dragged
    void updateCursor()
    {
        const bool sideways =
            fDrag == kDragVelocity || (fDrag == kDragNone && fPopup == kPopupNone && over(velocitySlider()));
        showCursor(sideways ? kMouseCursorLeftRight : kMouseCursorArrow);
    }

    // ---- Layout

    float bottom() const { return fH - 88; }         // where the footer starts
    Rect previousButton() const { return {kMargin, kHeaderY - 17, 34, 34}; }
    Rect nextButton() const { return {kMargin + 42, kHeaderY - 17, 34, 34}; }
    Rect titleArea() const { return {kMargin + 84, kHeaderY - 17, fTitleWidth + 32, 34}; }
    Rect viewSwitch() const { return {fW - 294, kHeaderY - 16, 104, 32}; }
    Rect modeSwitch() const { return {fW - 162, kHeaderY - 17, 138, 34}; }
    Rect keysArea() const { return {kMargin, kHeaderEnd, fW - 2 * kMargin, bottom() - kHeaderEnd - 72}; }
    Rect mapArea() const { return {kMargin, kHeaderEnd, fW - 2 * kMargin, bottom() - kHeaderEnd - 30}; }
    Rect mapColumns() const { const Rect m = mapArea(); return {m.x + 34, m.y, m.w - 34, m.h}; }

    float footerY() const { return fH - 56; }
    float footerGap() const { return std::floor((fW - 2 * kMargin - 570) / 4); }    // evenly between the five groups
    Rect transposeBox() const { return {kMargin, footerY(), 100, 32}; }
    Rect voiceSwitch() const { return {transposeBox().right() + footerGap(), footerY(), 116, 32}; }
    Rect velocitySwitch() const { return {voiceSwitch().right() + footerGap(), footerY(), 132, 32}; }
    // One unit of the track's width for each step from 1 to 127
    Rect velocitySlider() const { return {velocitySwitch().right() + footerGap(), footerY(), 142, 32}; }
    float velocityThumb() const { return sliderTrack(velocitySlider()).x + float(value(kParamVelocity) - 1); }
    Rect channelBox() const { return {fW - kMargin - 80, footerY(), 80, 32}; }

    Rect setCell(int i) const
    {
        constexpr float kGap = 4;
        const float w = (fW - 2 * kMargin + kGap) / 10, h = (fH - kHeaderEnd - kMargin + kGap) / 10;
        return {kMargin + float(i % 10) * w, kHeaderEnd + float(i / 10) * h, w - kGap, h - kGap};
    }

    Rect channelMenu() const { const Rect r = channelBox(); return {r.x + r.w - 172, r.y - 182, 172, 176}; }

    // 0 is Omni, across the top; 1 to 16 fill a grid
    Rect channelCell(int i) const
    {
        const Rect m = channelMenu();
        if (i == 0)
            return {m.x + 6, m.y + 6, m.w - 12, 30};
        return {m.x + 6 + ((i - 1) % 4) * 40.75f, m.y + 40 + ((i - 1) / 4) * 33.f, 37.75f, 30};
    }

    Rect keyRect(int k) const
    {
        const Rect a = keysArea();
        const float white = a.w / 7;
        const float slot = float((k + (k > 4)) / 2);
        if (isBlack(k))
            return {a.x + (slot + 1) * white - 33, a.y, 66, a.h * 0.6f};
        return {a.x + slot * white, a.y, white, a.h};
    }

    // The key or map column under the mouse, or -1
    int keyAt() const
    {
        if (fPopup != kPopupNone)
            return -1;
        if (fMap) {
            const Rect m = mapColumns();
            return m.has(fMx, fMy) ? std::min(11, int((fMx - m.x) / (m.w / 12))) : -1;
        }
        for (int black = 1; black >= 0; --black)
            for (int k = 0; k < kNumKeys; ++k)
                if (isBlack(k) == bool(black) && over(keyRect(k)))
                    return k;
        return -1;
    }

    // ---- Clicks

    void press(bool doubleClick)
    {
        if (fPopup == kPopupChannel) {
            for (int i = 0; i <= 16; ++i)
                if (over(channelCell(i)))
                    change(kParamChannel, i);
            if (!over(channelMenu()) || !channelGap())
                fPopup = kPopupNone;
            return;
        }
        if (over(previousButton()))
            return changeSet(set() - 1);
        if (over(nextButton()))
            return changeSet(set() + 1);
        if (over(titleArea())) {
            fPopup = fPopup == kPopupSets ? kPopupNone : kPopupSets;
            return;
        }
        if (const int i = choiceAt(viewSwitch(), 2); i >= 0) {
            fMap = i == 1;
            fPopup = kPopupNone;
            setState(kStateView, fMap ? "map" : "keys");
            return;
        }
        if (over(modeSwitch()))
            return change(kParamEnabled, !chordMode());

        if (fPopup == kPopupSets) {
            for (int i = 0; i < kNumSets; ++i)
                if (over(setCell(i))) {
                    changeSet(i);
                    fPopup = kPopupNone;
                    return;
                }
            return;
        }

        const int key = keyAt();
        if (key >= 0) {
            fDrag = kDragKeys;
            fEngine.pressKey(key);
        } else if (over(transposeBox())) {
            const float x = fMx - transposeBox().x;
            const int now = value(kParamTranspose);
            if (x < 32)
                change(kParamTranspose, std::max(-12, now - 1));
            else if (x >= transposeBox().w - 32)
                change(kParamTranspose, std::min(12, now + 1));
            else if (doubleClick)
                change(kParamTranspose, 0);
        } else if (over(voiceSwitch())) {
            change(kParamVoice, choiceAt(voiceSwitch(), 2));
        } else if (over(velocitySwitch())) {
            change(kParamVelocityMode, choiceAt(velocitySwitch(), 2));
        } else if (over(velocitySlider())) {
            // The handle jumps to a click on the track. Held by the handle, it moves with the mouse.
            const float fromThumb = fMx - velocityThumb();
            fDrag = kDragVelocity;
            fDragOffset = std::abs(fromThumb) <= 9 ? fromThumb : 0;
            editParameter(kParamVelocity, true);
            dragVelocity();
        } else if (over(channelBox())) {
            fPopup = kPopupChannel;
        }
    }

    // Inside the channel menu, but between its cells
    bool channelGap() const
    {
        for (int i = 0; i <= 16; ++i)
            if (over(channelCell(i)))
                return false;
        return true;
    }

    // ---- Drawing helpers

    // A key shape: square at the top, round at the bottom, slightly darker towards the bottom
    void keyShape(const Rect& r, float radius, uint32_t top, uint32_t low)
    {
        beginPath();
        moveTo(r.x, r.y);
        lineTo(r.x + r.w, r.y);
        lineTo(r.x + r.w, r.y + r.h - radius);
        quadTo(r.x + r.w, r.y + r.h, r.x + r.w - radius, r.y + r.h);
        lineTo(r.x + radius, r.y + r.h);
        quadTo(r.x, r.y + r.h, r.x, r.y + r.h - radius);
        closePath();
        fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, rgb(top), rgb(low)));
        fill();
    }

    std::pair<std::string, std::string> keyLines(int k) const
    {
        return splitChordName(transposeChordName(kChordSets[set()].chords[k].name, value(kParamTranspose)));
    }

    std::string lastNotes() const
    {
        std::string out;
        for (const int n : fShown.last.notes)
            if (n >= 0)
                out += (out.empty() ? "" : "  ") + noteName(n);
        return out;
    }

    std::string lastName() const
    {
        return transposeChordName(kChordSets[fShown.last.set].chords[fShown.last.key].name, fShown.last.transpose);
    }

    // ---- Parts of the display

    void drawHeader()
    {
        arrowButton(previousButton(), kPointLeft, kField, kHover);
        arrowButton(nextButton(), kPointRight, kField, kHover);

        const std::string title = std::to_string(set() + 1) + " - " + kChordSets[set()].genre;
        const float x = titleArea().x + 8;
        fTitleWidth = label(true, 20, kText, title, x, kHeaderY, kLeft, std::max(120.f, viewSwitch().x - x - 40));
        const bool open = fPopup == kPopupSets;
        chevron(x + fTitleWidth + 15, kHeaderY + 1, open ? kPointUp : kPointDown, hot(titleArea()) ? kText : kMuted);

        segments(viewSwitch(), kViewNames, 2, fMap, kText, kOnAccent);
        toggle(modeSwitch(), "Chord mode", chordMode());
    }

    void drawSetPicker()
    {
        for (int i = 0; i < kNumSets; ++i) {
            const Rect r = setCell(i);
            const bool selected = i == set();
            box(r, 4, selected ? kAccent : hot(r) ? kHover : kCard);
            label(true, 12, selected ? kOnAccent : kText, std::to_string(i + 1), r.x + 6, r.y + r.h * 0.3f, kLeft, r.w);
            label(false, 11, selected ? kOnAccent : kSoft, kChordSets[i].shortGenre, r.x + 6, r.y + r.h * 0.72f, kLeft,
                  r.w - 9);
        }
    }

    void drawKeys()
    {
        const int hotKey = fDrag == kDragVelocity ? -1 : keyAt();
        for (int k = 0; k < kNumKeys; ++k) {
            if (isBlack(k))
                continue;
            const Rect r = keyRect(k);
            const bool on = lit(k);
            if (on)
                keyShape({r.x + 1, r.y, r.w - 2, r.h}, 6, kAccentTop, kAccent);
            else
                keyShape({r.x + 1, r.y, r.w - 2, r.h}, 6, k == hotKey ? 0xFFFFFF : 0xF1F2F4, k == hotKey ? 0xFFFFFF : 0xDFE1E5);
            const uint32_t colour = on ? kOnAccent : chordMode() ? kBackground : kGrey;
            const auto lines = keyLines(k);
            label(true, 17, colour, lines.first, r.cx(), r.y + r.h - 56, kCentre, r.w - 10);
            label(false, 13, colour, lines.second, r.cx(), r.y + r.h - 37, kCentre, r.w - 10);
            label(false, 12, on ? kOnAccent : kKeyLabel, keyName(k), r.cx(), r.y + r.h - 17, kCentre, r.w);
        }
        for (int k = 0; k < kNumKeys; ++k) {
            if (!isBlack(k))
                continue;
            const Rect r = keyRect(k);
            const bool on = lit(k);
            keyShape({r.x - 3, r.y, r.w + 6, r.h + 3}, 8, kBackground, kBackground);
            if (on)
                keyShape(r, 5, kAccentTop, kAccent);
            else
                keyShape(r, 5, k == hotKey ? kHover : kCard, k == hotKey ? kTrack : 0x363A43);
            const uint32_t colour = on ? kOnAccent : chordMode() ? kText : kGrey;
            const auto lines = keyLines(k);
            label(true, 14, colour, lines.first, r.cx(), r.y + r.h - 51, kCentre, r.w - 6);
            label(false, 12, colour, lines.second, r.cx(), r.y + r.h - 34, kCentre, r.w - 6);
            label(false, 12, on ? kOnAccent : kSoft, keyName(k), r.cx(), r.y + r.h - 16, kCentre, r.w);
        }
    }

    void drawReadout()
    {
        const float y = bottom() - 52;
        if (!chordMode() || fShown.last.key < 0) {
            label(true, 17, kText, chordMode() ? "Play a key" : "Pass-through", kMargin, y + 13, kLeft, 186);
            label(false, 13, kMuted, chordMode() ? "or click one here" : "Notes go through unchanged", kMargin, y + 36, kLeft,
                  186);
            return;
        }
        const bool held = fShown.keys != 0;
        const std::string name = lastName();
        if (name.empty()) {
            label(true, 20, held ? kAccent : kMuted, lastNotes(), kMargin, y + 24, kLeft, 186);
            return;
        }
        label(true, 23, held ? kAccent : kMuted, name, kMargin, y + 13, kLeft, 186);
        label(false, 13.5f, held ? kSoft : kMuted, lastNotes(), kMargin, y + 37, kLeft, 186);
    }

    void drawMiniKeyboard()    // the notes sounding now
    {
        const Rect r = {220, bottom() - 50, fW - 220 - kMargin, 46};
        const float step = r.w / kMiniWhites;
        for (int pass = 0; pass < 2; ++pass) {
            float x = r.x;
            for (int n = kMiniLow; n <= kMiniHigh; ++n) {
                const bool on = fShown.sounding[n - kMiniLow];
                if (isBlack(n % 12)) {
                    if (pass == 1)
                        box({x - step * 0.3f, r.y, step * 0.6f, r.h * 0.58f}, 1, on ? kAccent : kBackground);
                } else {
                    if (pass == 0)
                        box({x, r.y, step - 1, r.h}, 1.5f, on ? kAccent : kMiniKey);
                    x += step;
                }
            }
        }
    }

    void drawMap()
    {
        const Rect area = mapArea(), columns = mapColumns();
        const ChordSet& chords = kChordSets[set()];
        const int shift = value(kParamTranspose);
        int low = 127, high = 0;
        for (const Chord& c : chords.chords)
            for (const int n : c.notes)
                if (n >= 0) {
                    low = std::min(low, n);
                    high = std::max(high, n);
                }
        low += shift;
        high += shift;

        const float step = (area.h - 62) / float(high - low + 1);     // leaves room for the labels below
        const float bar = std::clamp(step - 1, 3.f, 8.f);
        const float width = columns.w / 12;
        const int hotKey = fDrag == kDragVelocity ? -1 : keyAt();
        const auto height = [&](int note) { return area.y + 4 + (float(high - note) + 0.5f) * step; };

        for (int k = 0; k < kNumKeys; ++k) {
            const Rect c = {columns.x + k * width, area.y, width, area.h};
            if (lit(k))
                box(c, 6, kLitColumn);
            else if (k == hotKey)
                box(c, 6, kField);
            else if (isBlack(k))
                box(c, 6, kPanel);
        }
        for (int n = 0; n <= 120; n += 12) {         // a line and a label at every C
            if (n < low || n > high)
                continue;
            beginPath();
            moveTo(area.x + 30, height(n));
            lineTo(area.x + area.w, height(n));
            strokeColor(rgb(kHover));
            strokeWidth(1);
            stroke();
            label(false, 12, kMuted, noteName(n), area.x, height(n), kLeft, 30);
        }
        for (int k = 0; k < kNumKeys; ++k) {
            const float x = columns.x + k * width, cx = x + width / 2;
            const bool on = lit(k);
            for (const int n : chords.chords[k].notes)
                if (n >= 0)
                    box({x + 8, height(n + shift) - bar / 2, width - 16, bar}, 2,
                        on ? kAccent : chordMode() ? kSoft : kBarLine);
            const uint32_t colour = on ? kAccent : chordMode() ? kText : kGrey;
            const auto lines = keyLines(k);
            const float base = area.y + area.h;
            label(false, 12, on ? kAccent : kMuted, keyName(k), cx, base - 43, kCentre, width);
            label(true, 14, colour, lines.first, cx, base - 26, kCentre, width - 6);
            label(false, 12, colour, lines.second, cx, base - 10, kCentre, width - 6);
        }
    }

    void drawMapReadout()
    {
        const float y = bottom() - 12;
        if (!chordMode() || fShown.last.key < 0) {
            label(false, 14, kMuted, chordMode() ? "Play a key, or click a column" : "Pass-through: notes go through unchanged",
                  kMargin, y, kLeft, 400);
            return;
        }
        const bool held = fShown.keys != 0;
        const float w = label(true, 17, held ? kAccent : kMuted, lastName(), kMargin, y, kLeft, 200);
        label(false, 13.5f, held ? kSoft : kMuted, lastNotes(), kMargin + (w > 0 ? w + 14 : 0), y, kLeft, 300);
    }

    void drawFooter()
    {
        const Rect t = transposeBox(), minus = {t.x, t.y, 32, t.h}, plus = {t.right() - 32, t.y, 32, t.h};
        caption("Transpose", t);
        box(t, 6, kField);
        for (const Rect& r : {minus, plus}) {
            if (hot(r))
                box(r, 6, kHover);
            box({r.cx() - 5, r.cy() - 1, 10, 2}, 0, kText);
        }
        box({plus.cx() - 1, plus.cy() - 5, 2, 10}, 0, kText);
        const int transpose = value(kParamTranspose);
        label(true, 13.5f, kText, (transpose > 0 ? "+" : "") + std::to_string(transpose), t.cx(), t.cy(), kCentre, 34);

        caption("Voice", voiceSwitch());
        segments(voiceSwitch(), kVoiceNames, 2, value(kParamVoice), kAccent, kOnAccent);

        const bool fixed = value(kParamVelocityMode) != 0;
        const int velocity = value(kParamVelocity);
        caption("Velocity", velocitySwitch());
        segments(velocitySwitch(), kVelocityNames, 2, fixed, kAccent, kOnAccent);
        slider(velocitySlider(), "Fixed at", std::to_string(velocity), float(velocity - 1) / 126, fDrag == kDragVelocity, fixed);

        const Rect c = channelBox();
        const int channel = value(kParamChannel);
        caption("Channel", c);
        box(c, 6, fPopup == kPopupChannel || hot(c) ? kHover : kField);
        label(false, 13.5f, kText, channel ? "Ch " + std::to_string(channel) : "Omni", c.x + 11, c.cy(), kLeft, 44);
        chevron(c.right() - 16, c.cy() + 1, kPointDown, kMuted);
    }

    void drawChannelMenu()
    {
        const Rect m = channelMenu();
        beginPath();
        rect(m.x - 16, m.y - 12, m.w + 32, m.h + 36);
        fillPaint(boxGradient(m.x, m.y + 4, m.w, m.h, 8, 16, Color(0, 0, 0, 0.6f), Color(0, 0, 0, 0.f)));
        fill();
        box({m.x - 1, m.y - 1, m.w + 2, m.h + 2}, 9, kTrack);
        box(m, 8, kPanel);
        for (int i = 0; i <= 16; ++i) {
            const Rect r = channelCell(i);
            const bool selected = i == value(kParamChannel);
            box(r, 4, selected ? kAccent : hot(r) ? kHover : kCard);
            label(false, 13, selected ? kOnAccent : kText, i ? std::to_string(i) : "Omni", r.cx(), r.cy(), kCentre, r.w);
        }
    }

    Engine& fEngine;
    int fValues[kParamCount] = {};
    bool fMap = false;
    Popup fPopup = kPopupNone;
    Snapshot fShown;

    float fTitleWidth = 100;
    Drag fDrag = kDragNone;
    float fDragOffset = 0;                           // from the velocity slider's handle to the mouse

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChordUI)
};

UI* createUI() { return new ChordUI(); }

END_NAMESPACE_DISTRHO
