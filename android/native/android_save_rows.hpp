#pragma once

#include "gui.hpp"

#include <algorithm>
#include <cmath>

namespace noxsdl::android {

inline float saveTitleOffset(float overflow, float elapsed, float scale)
{
    if (overflow <= 0) return 0;
    constexpr float pause = 0.9f;
    const float speed = 38.0f * scale;
    const float travel = overflow / speed;
    const float phase = std::fmod(elapsed, 2 * (pause + travel));
    return phase < pause + travel ? std::max(0.0f, phase - pause) * speed
                                  : std::min(overflow, (2 * (pause + travel) - phase) * speed);
}

inline void drawSaveRows(gui::Window& list, gui::Painter& p, const gui::Window& dates,
                         const gui::Window& titles, std::uint64_t opened)
{
    const auto pos = list.screenPos();
    const int step = gui::listLineHeight(list) + 1;
    p.fill(pos.x, pos.y, list.rect.w, list.rect.h, list.backgroundColor);

    Font* dateFont = p.font(dates.largeFont);
    Font* titleFont = p.font(titles.largeFont);
    if (!dateFont || !titleFont) return;
    const float scale = p.scale();
    const auto box = p.toOutput(pos.x, pos.y, list.rect.w, list.rect.h);
    const float pad = 5.0f * scale;
    int dateSize = p.pixelSize(dates.largeFont);
    const auto dateWidth = [&] {
        float widest = 0;
        for (const auto& line : dates.lines) {
            widest = std::max(widest, dateFont->measure(line.text, dateSize));
        }
        return widest;
    };
    // Let the timestamp column grow with its text. Keep enough room for the title even
    // when a large font is active, reducing only the date font if the timestamp needs it.
    const float maxDateWidth = box.w * 0.75f - 2 * pad;
    float widest = dateWidth();
    while (widest > maxDateWidth && dateSize > 1) {
        --dateSize;
        widest = dateWidth();
    }
    const float titleLeft = box.x + std::max(dates.rect.w * scale, widest + 2 * pad) + pad;
    const float titleWidth = box.x + box.w - pad - titleLeft;
    const int titleSize = p.pixelSize(titles.largeFont);
    const int first = std::max(0, list.scroll);
    const int end = std::min(static_cast<int>(list.lines.size()), first + list.rect.h / step);
    const auto textColor = [](const gui::Window::Line& line) {
        return SDL_Color{line.color.r, line.color.g, line.color.b, 255};
    };
    const auto lineY = [&](int row, Font& font, int size) {
        return box.y + (row - first) * step * scale + (step * scale - font.lineHeight(size)) * 0.5f;
    };
    for (int row = first; row < end; ++row) {
        if (row == list.selectedLine || list.lines[row].marked) {
            p.fill(pos.x, pos.y + (row - first) * step, list.rect.w, step, dates.selectedColor);
        }
        const auto& date = dates.lines[row];
        dateFont->draw(date.text, box.x + pad, lineY(row, *dateFont, dateSize), dateSize, textColor(date));
    }

    SDL_Renderer* renderer = p.renderer();
    const bool hadClip = SDL_RenderClipEnabled(renderer);
    SDL_Rect previous{};
    if (hadClip) SDL_GetRenderClipRect(renderer, &previous);
    const int left = static_cast<int>(std::ceil(titleLeft));
    const int top = static_cast<int>(std::floor(box.y));
    SDL_Rect clip{left, top, static_cast<int>(std::floor(titleLeft + titleWidth)) - left,
                  static_cast<int>(std::ceil(box.y + box.h)) - top};
    if (clip.w <= 0 || (hadClip && !SDL_GetRectIntersection(&clip, &previous, &clip))) return;
    SDL_SetRenderClipRect(renderer, &clip);
    const float elapsed = static_cast<float>(SDL_GetTicks() - opened) / 1000.0f;
    for (int row = first; row < end; ++row) {
        const auto& title = titles.lines[row];
        const float overflow = titleFont->measure(title.text, titleSize) - titleWidth;
        titleFont->draw(title.text, titleLeft - saveTitleOffset(overflow, elapsed, scale),
                        lineY(row, *titleFont, titleSize), titleSize, textColor(title));
    }
    SDL_SetRenderClipRect(renderer, hadClip ? &previous : nullptr);
}

inline void setupSaveRows(gui::Window& list, gui::Window& dates, gui::Window& titles)
{
    // Keep the columns' data for the native selection and save handlers. One clickable list
    // draws both columns, so a tap anywhere in a row always resolves to the same slot.
    dates.show(false);
    titles.show(false);
    for (auto& title : titles.lines) {
        std::replace_if(title.text.begin(), title.text.end(),
                        [](char c) { return c == '\r' || c == '\n' || c == '\t'; }, ' ');
    }
    list.status &= ~nox::gui::status::NoInput;
    const int lineHeight = gui::listLineHeight(list);
    for (auto& line : list.lines) line.height = lineHeight;
    // SelChar leaves space between the list and the buttons. Use it to show the last slot.
    list.rect.h = std::max(list.rect.h, static_cast<int>(list.lines.size()) * (lineHeight + 1));
    list.scroll = dates.scroll = titles.scroll = 0;
    list.draw = [&dates, &titles, opened = SDL_GetTicks()](gui::Window& self, gui::Painter& p) {
        drawSaveRows(self, p, dates, titles, opened);
    };
}

} // namespace noxsdl::android
