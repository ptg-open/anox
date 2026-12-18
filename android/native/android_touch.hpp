#pragma once

#include "app.hpp"
#include "cursor_pick.hpp"

#include <array>
#include <cmath>
#include <fstream>
#include <optional>

namespace noxsdl::android {

struct TouchState {
    std::optional<SDL_FingerID> stick;
    SDL_FPoint stickVector{};
    bool stickMoving = false;
    SDL_FPoint direction{1, 0};
    std::optional<SDL_FingerID> pointer;
    SDL_FPoint pointerAt{};
    SDL_FPoint pointerStart{};
    bool bookSwipe = false;
    std::optional<std::uint16_t> draggedItemType;
    std::uint16_t itemShortcut = 0;
    std::optional<SDL_FingerID> action;
    int actionIndex = 0;
    SDL_FPoint actionStart{};
    bool dragged = false;
    std::optional<int> pendingSlot;
    std::optional<SDL_FPoint> destination;
    bool tapMovement = false;
    bool closePanels = true;
    bool attack = false;
    bool resumeRequired = false;
    bool background = false;
};

inline TouchState touch;

inline void loadTouchSettings()
{
    std::ifstream input(backend::settingsDirectory({}) / "touch-settings");
    int tap = 0, close = 1;
    input >> tap >> close;
    touch.tapMovement = tap != 0;
    touch.closePanels = close != 0;
    std::ifstream(backend::settingsDirectory({}) / "item-shortcut") >> touch.itemShortcut;
}

inline bool controlsVisible(const App& app)
{
    return app.live && app.view && playing(app.live->client()) && !app.joinWaiting &&
           !(app.cinematics && app.cinematics->screenUp()) &&
           !(app.quitMenu && app.quitMenu->isOpen()) && !(app.options && app.options->isOpen()) &&
           !(app.tradeScreens && (app.tradeScreens->shopOpen() || app.tradeScreens->dialogOpen() ||
                                  app.tradeScreens->tradeOpen()));
}

inline float buttonSize(const App& app) { return std::clamp(app.camera.viewHeight * 0.118f, 38.0f, 120.0f); }

inline SDL_FRect stickBounds(const App& app)
{
    const float size = buttonSize(app);
    return {size * 0.28f, app.camera.viewHeight - size * 3.34f, size * 1.55f, size * 1.55f};
}

inline constexpr std::array labels{"1", "2", "3", "4", "5", "Hit", "Set", "HP", "MP", "Bag", "Book", "Menu", "Jump", "Item"};
inline constexpr int itemButton = static_cast<int>(labels.size()) - 1;

inline SDL_FRect buttonBounds(const App& app, int index)
{
    const float size = buttonSize(app);
    const float step = size * 1.06f;
    if (index >= 9) {
        const int fromRight = static_cast<int>(labels.size()) - 1 - index;
        return {app.camera.viewWidth - size * 1.16f - fromRight * step,
                size * 0.25f, size, size * 0.8f};
    }
    const float right = app.camera.viewWidth - size * 2.22f;
    const float bottom = app.camera.viewHeight - size * 1.28f;
    return {right - (2 - index % 3) * step, bottom - (2 - index / 3) * step, size, size};
}

inline bool contains(SDL_FRect box, SDL_FPoint point) { return SDL_PointInRectFloat(&point, &box); }

inline void dismissPanels(App& app)
{
    if (!touch.closePanels) return;
    if (app.inventory && app.inventory->isOpen()) app.inventory->close();
    if (app.book && app.book->isOpen()) app.book->hide();
}

inline SDL_FPoint worldPoint(const App& app, SDL_FPoint screen)
{
    return {app.camera.left() + screen.x / app.camera.zoom, app.camera.top() + screen.y / app.camera.zoom};
}

inline void fire(App& app, int slot, std::optional<SDL_FPoint> manual)
{
    auto& client = app.live->client();
    const auto position = client.position();
    if (!position) return;
    const pad::WorldPoint from{static_cast<float>(position->first), static_cast<float>(position->second)};
    const pad::StickVec aim{touch.direction.x, touch.direction.y};
    const auto& candidates = app.padPlay.enemies;
    pad::Targeter picker;
    const auto id = manual ? std::optional<std::uint16_t>{} :
        picker.update({.from = from, .dir = aim, .idle = true, .enemies = candidates});
    SDL_FPoint point{from.x + aim.x * pad::kCastAhead, from.y + aim.y * pad::kCastAhead};
    if (manual) {
        point = *manual;
    } else if (id) {
        for (const auto& enemy : candidates) {
            if (enemy.id == *id) point = {enemy.at.x, enemy.at.y};
        }
    }
    client.setCursor(static_cast<int>(point.x), static_cast<int>(point.y));
    client.setCursorSprite(id);
    client.face(pick::facing(from.x, from.y, point.x, point.y, std::nullopt));
    if (slot == 5) touch.attack = true;
    else castSlot(app, static_cast<std::size_t>(slot));
}

inline bool aimedSlot(const App& app, int index)
{
    if (index == 5) return true;
    const auto slot = app.bars.current()[static_cast<std::size_t>(index)];
    if (!slot.id) return false;
    if (isWarrior(app)) return pad::abilityAim(slot.id) != pad::SpellAim::Self;
    return pad::spellAim(nox::client::spellFlags(app.things, slot.id), slot.target) != pad::SpellAim::Self;
}

inline void runButton(App& app, int index, SDL_FPoint point)
{
    if (index == itemButton) {
        auto& client = app.live->client();
        for (const auto& [id, item] : client.world().self().inventory) {
            if (item.typeId == touch.itemShortcut) {
                client.use(id);
                return;
            }
        }
        return;
    }
    if (index < 6) {
        if (touch.dragged) {
            if (std::hypot(point.x - touch.actionStart.x, point.y - touch.actionStart.y) < buttonSize(app) * 0.3f) return;
            fire(app, index, worldPoint(app, point));
        } else if (touch.tapMovement && aimedSlot(app, index)) {
            touch.pendingSlot = touch.pendingSlot == index ? std::nullopt : std::optional<int>(index);
        } else {
            fire(app, index, std::nullopt);
        }
        return;
    }
    constexpr std::array actions{"NextSpellSet", "QuickHealth", "QuickMana",
                                 "ToggleInventory", "ToggleBook", "ToggleQuitMenu", "Jump"};
    liveControls(app, {actions[static_cast<std::size_t>(index - 6)]});
}

inline void pointerEvent(App& app, const SDL_TouchFingerEvent& finger, SDL_FPoint raw)
{
    const bool motion = finger.type == SDL_EVENT_FINGER_MOTION;
    SDL_Event mouse{};
    if (motion || finger.type == SDL_EVENT_FINGER_DOWN) {
        mouse.motion.type = SDL_EVENT_MOUSE_MOTION;
        mouse.motion.windowID = finger.windowID;
        mouse.motion.x = raw.x;
        mouse.motion.y = raw.y;
        mouse.motion.xrel = raw.x - touch.pointerAt.x;
        mouse.motion.yrel = raw.y - touch.pointerAt.y;
        SDL_PushEvent(&mouse);
    }
    if (!motion) {
        mouse = {};
        mouse.button.type = finger.type == SDL_EVENT_FINGER_DOWN ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        mouse.button.windowID = finger.windowID;
        mouse.button.button = SDL_BUTTON_LEFT;
        mouse.button.down = finger.type == SDL_EVENT_FINGER_DOWN;
        mouse.button.clicks = 1;
        mouse.button.x = raw.x;
        mouse.button.y = raw.y;
        SDL_PushEvent(&mouse);
    }
    touch.pointerAt = raw;
    app.testMouse = raw;
}

inline bool handleTouch(App& app, const SDL_Event& event)
{
    if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
        touch.background = true;
        if (app.audio) app.audio->setActivityAudioPaused(true);
    }
    if (event.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        touch.background = false;
        if (app.audio && !touch.resumeRequired) app.audio->setActivityAudioPaused(false);
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
        touch.stick.reset();
        touch.pointer.reset();
        touch.action.reset();
        touch.destination.reset();
        touch.pendingSlot.reset();
        touch.attack = false;
        if (app.tradeScreens) app.tradeScreens->cancelStockTouch();
        if (app.input) app.input->releaseAll();
        if (app.inventory) app.inventory->cancelDrag();
        if (app.book) app.book->cancelDrag();
        if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND && app.host && app.live && soloGame(app) &&
            !app.host->paused()) {
            const bool canSave = controlsVisible(app) && app.host->mayOpenMenu();
            if (canSave) {
                std::string previous;
                std::ifstream(app.saveRoot / "recovery") >> previous;
                app.host->requestSave(previous == "RECOVERY_A" ? "RECOVERY_B" : "RECOVERY_A");
                SDL_Log("Android interruption: requested a recovery save");
            }
            app.host->pause(1);
            touch.resumeRequired = true;
        }
        return false;
    }
    if (event.type != SDL_EVENT_FINGER_DOWN && event.type != SDL_EVENT_FINGER_MOTION &&
        event.type != SDL_EVENT_FINGER_UP && event.type != SDL_EVENT_FINGER_CANCELED) return false;

    const auto& finger = event.tfinger;
    int width = 0, height = 0;
    SDL_GetWindowSize(app.window, &width, &height);
    const SDL_FPoint raw{finger.x * width, finger.y * height};
    SDL_FPoint point = raw;
    intoGameArea(app, point.x, point.y);
    const auto id = finger.fingerID;
    const bool down = event.type == SDL_EVENT_FINGER_DOWN;
    const bool cancelled = event.type == SDL_EVENT_FINGER_CANCELED;
    const bool release = event.type == SDL_EVENT_FINGER_UP || cancelled;

    if (touch.resumeRequired) {
        if (release && !cancelled) {
            touch.resumeRequired = false;
            if (app.host) app.host->pause(0);
            if (app.audio) app.audio->setActivityAudioPaused(false);
        }
        return true;
    }
    if (app.movie && app.movie->active()) {
        if (release && !cancelled) {
            SDL_Event skip{};
            skip.key.type = SDL_EVENT_KEY_DOWN;
            skip.key.windowID = finger.windowID;
            skip.key.key = SDLK_ESCAPE;
            skip.key.scancode = SDL_SCANCODE_ESCAPE;
            skip.key.down = true;
            SDL_PushEvent(&skip);
        }
        return true;
    }

    if (touch.action == id) {
        touch.dragged |= std::hypot(point.x - touch.actionStart.x, point.y - touch.actionStart.y) > buttonSize(app) * 0.36f;
        if (release) {
            touch.action.reset();
            if (!cancelled && controlsVisible(app)) runButton(app, touch.actionIndex, point);
        }
        return true;
    }
    if (touch.stick == id) {
        const auto box = stickBounds(app);
        touch.stickVector = {point.x - box.x - box.w / 2, point.y - box.y - box.h / 2};
        if (release) touch.stick.reset();
        return true;
    }
    if (touch.pointer == id) {
        if (cancelled) {
            if (app.input) app.input->releaseAll();
            if (app.inventory) app.inventory->cancelDrag();
            if (app.book) app.book->cancelDrag();
            touch.pointer.reset();
            return true;
        }
        if (release && touch.draggedItemType && app.inventory && app.inventory->dragging() &&
            contains(buttonBounds(app, itemButton), point)) {
            touch.itemShortcut = *touch.draggedItemType;
            std::ofstream(backend::settingsDirectory({}) / "item-shortcut") << touch.itemShortcut;
            app.inventory->cancelDrag();
            touch.pointer.reset();
            return true;
        }
        if (release && !cancelled && app.book && app.book->isOpen()) {
            if (const auto spell = app.book->dragging(); spell != 0) {
                for (int i = 0; i < 5; ++i) {
                    if (contains(buttonBounds(app, i), point)) {
                        app.book->cancelDrag();
                        bookSpellToSlot(app, spell, i);
                        touch.pointer.reset();
                        return true;
                    }
                }
            } else if (touch.bookSwipe && std::abs(raw.x - touch.pointerStart.x) > width * 0.09f &&
                       std::abs(raw.y - touch.pointerStart.y) < height * 0.08f) {
                app.book->cancelDrag();
                app.book->swipe(raw.x < touch.pointerStart.x, bookContext(app));
                touch.pointer.reset();
                return true;
            }
        }
        pointerEvent(app, finger, raw);
        if (release) touch.pointer.reset();
        return true;
    }
    if (!touch.pointer && app.tradeScreens &&
        app.tradeScreens->touchStock(finger, point, app.camera.viewWidth, app.camera.viewHeight)) {
        app.testMouse = raw;
        return true;
    }
    if (!down) return true;

    if (controlsVisible(app)) {
        if (!touch.tapMovement && !touch.stick && contains(stickBounds(app), point)) {
            touch.stick = id;
            touch.stickVector = {};
            touch.stickMoving = false;
            return true;
        }
        for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
            if (!touch.action && contains(buttonBounds(app, i), point)) {
                touch.action = id;
                touch.actionIndex = i;
                touch.actionStart = point;
                touch.dragged = false;
                return true;
            }
        }
        const auto& camera = app.camera;
        const bool panel = (app.inventory && app.inventory->contains(point.x, point.y, camera.viewWidth, camera.viewHeight)) ||
                           (app.book && app.book->contains(point.x, point.y, camera.viewWidth, camera.viewHeight));
        if (!panel && touch.pendingSlot) {
            fire(app, *touch.pendingSlot, worldPoint(app, point));
            touch.pendingSlot.reset();
            return true;
        }
        if (!panel && touch.tapMovement && contains(SDL_FRect{0, 0, static_cast<float>(camera.viewWidth),
                                                               camera.viewHeight - buttonSize(app)}, point)) {
            dismissPanels(app);
            touch.destination = worldPoint(app, point);
        }
    }
    if (!touch.pointer) {
        touch.pointer = id;
        touch.pointerStart = raw;
        touch.draggedItemType.reset();
        if (app.live && app.inventory && app.inventory->isOpen()) {
            const auto& world = app.live->client().world();
            const auto hovered = app.inventory->hoverAt(point.x, point.y, app.camera.viewWidth, app.camera.viewHeight, world);
            if (hovered.item) {
                const auto& items = world.self().inventory;
                const auto item = items.find(*hovered.item);
                if (item != items.end()) touch.draggedItemType = item->second.typeId;
            }
        }
        touch.bookSwipe = app.book && app.book->isOpen() &&
                          app.book->contains(point.x, point.y, app.camera.viewWidth, app.camera.viewHeight);
        pointerEvent(app, finger, raw);
    }
    return true;
}

inline PadSteer steerTouch(App& app, PadSteer fallback)
{
    if (!controlsVisible(app)) {
        touch.destination.reset();
        touch.attack = false;
        return fallback;
    }
    auto& client = app.live->client();
    const auto pos = client.position();
    if (!pos) return fallback;
    app.padPlay.from = {static_cast<float>(pos->first), static_cast<float>(pos->second)};
    app.padPlay.collecting = true;
    SDL_FPoint way{};
    if (touch.stick) {
        way = touch.stickVector;
        if (std::hypot(way.x, way.y) < buttonSize(app) * 0.12f) {
            touch.stickMoving = false;
            return fallback;
        }
        if (!touch.stickMoving) dismissPanels(app);
        touch.stickMoving = true;
    } else if (touch.destination) {
        way = {touch.destination->x - pos->first, touch.destination->y - pos->second};
        if (std::hypot(way.x, way.y) < 11) {
            touch.destination.reset();
            return fallback;
        }
    } else {
        return fallback;
    }
    const float length = std::hypot(way.x, way.y);
    touch.direction = {way.x / length, way.y / length};
    client.move(pick::facing(0, 0, way.x, way.y, std::nullopt));
    return PadSteer::Moves;
}

inline void drawTouch(const App& app)
{
    if ((!controlsVisible(app) && !touch.resumeRequired) || !app.font) return;
    SDL_SetRenderDrawBlendMode(app.renderer, SDL_BLENDMODE_BLEND);
    const auto drawButton = [&](SDL_FRect box, std::string_view label, bool active) {
        SDL_SetRenderDrawColor(app.renderer, 38, 31, 26, active ? 240 : 186);
        SDL_RenderFillRect(app.renderer, &box);
        SDL_SetRenderDrawColor(app.renderer, 222, 186, 123, 210);
        SDL_RenderRect(app.renderer, &box);
        app.font->draw(label, box.x + box.w * 0.12f, box.y + box.h * 0.24f,
                       static_cast<int>(box.h * 0.32f), SDL_Color{255, 235, 199, 255});
    };
    if (touch.resumeRequired) {
        const float size = buttonSize(app);
        drawButton({app.camera.viewWidth * 0.5f - 1.4f * size, app.camera.viewHeight * 0.47f,
                    2.8f * size, size}, "Tap to resume", true);
        return;
    }
    if (!touch.tapMovement) drawButton(stickBounds(app), "Move", touch.stick.has_value());
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        const auto box = buttonBounds(app, i);
        const auto slot = i < 5 ? app.bars.current()[static_cast<std::size_t>(i)].id : 0;
        const bool itemAssigned = i == itemButton && touch.itemShortcut != 0;
        drawButton(box, slot || itemAssigned ? "" : labels[static_cast<std::size_t>(i)],
                   touch.pendingSlot == i || (touch.action && touch.actionIndex == i));
        if (itemAssigned && app.inventory) {
            const float scale = Hud::scale(app.camera.viewWidth, app.camera.viewHeight);
            app.inventory->drawItem(app.renderer, touch.itemShortcut, {0xFF, 0xFF, 0xFF, 0xFF},
                                    (box.x + box.w * 0.5f) / scale, (box.y + box.h * 0.5f) / scale, scale);
        }
        if (slot && app.hud && app.sprites) {
            app.hud->drawDragged(app.renderer, *app.sprites, slot, isWarrior(app),
                                 box.x + box.w * 0.5f, box.y + box.h * 0.5f,
                                 app.camera.viewWidth, app.camera.viewHeight);
        }
    }
}

} // namespace noxsdl::android
