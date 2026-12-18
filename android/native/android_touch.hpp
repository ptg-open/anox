#pragma once

#include "app.hpp"
#include "android_camera.hpp"
#include "android_ui_zoom.hpp"
#include "android_touch_art.hpp"
#include "backend_hooks.hpp"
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
    bool mouseAiming = false;
    bool closePanels = true;
    bool attack = false;
    bool combatAim = false;
    bool resumeRequired = false;
    bool background = false;
    CameraTouch camera;
    const LiveSession* cameraSession = nullptr;
    std::uint32_t cameraMap = 0;
    std::optional<SDL_FPoint> worldTap;
    std::optional<int> worldTapSlot;
};

inline TouchState touch;

inline void loadTouchSettings()
{
    std::ifstream input(backend::settingsDirectory({}) / "touch-settings");
    int tap = 0, close = 1;
    input >> tap >> close;
    touch.tapMovement = tap != 0;
    touch.closePanels = close != 0;
    float zoom = 1.0f;
    std::ifstream zoomFile(backend::settingsDirectory({}) / "camera-zoom");
    if ((zoomFile >> zoom) && std::isfinite(zoom)) {
        touch.camera.zoom = std::clamp(zoom, minZoom, maxZoom);
    }
    std::ifstream(backend::settingsDirectory({}) / "item-shortcut") >> touch.itemShortcut;
}

inline bool controlsVisible(const App& app)
{
    return app.live && app.view && playing(app.live->client()) && !app.joinWaiting &&
           !(app.cinematics && app.cinematics->screenUp()) &&
           app.renderGui && !menuWindowUp(app) && !app.mapHeld &&
           !(app.tradeScreens && (app.tradeScreens->shopOpen() || app.tradeScreens->dialogOpen() ||
                                  app.tradeScreens->tradeOpen() || app.tradeScreens->touchModalOpen()));
}

inline void saveZoom()
{
    const auto path = backend::settingsDirectory({}) / "camera-zoom";
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream output(temporary);
    output << touch.camera.zoom << '\n';
    output.close();
    if (output) {
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
    }
}

inline bool cameraEnabled(const App& app)
{
    return app.live && !app.view3d.active() && !app.replay;
}

inline void syncCamera(const App& app)
{
    if (touch.cameraSession == app.live.get() && touch.cameraMap == app.liveMapLoads) return;
    if (touch.camera.pinch && touch.camera.pinch->moving) saveZoom();
    touch.camera.clearFingers();
    touch.camera.recenter();
    touch.worldTap.reset();
    touch.worldTapSlot.reset();
    touch.destination.reset();
    touch.pendingSlot.reset();
    touch.cameraSession = app.live.get();
    touch.cameraMap = app.liveMapLoads;
}

inline void followCamera(App& app, SDL_FPoint player)
{
    syncCamera(app);
    if (cameraEnabled(app)) {
        touch.camera.follow = player;
        if (controlsVisible(app)) {
            touch.camera.update(viewZoom(app), app.camera.viewWidth, app.camera.viewHeight,
                                8.0f * std::max(1.0f, SDL_GetWindowDisplayScale(app.window)));
        }
        touch.camera.constrain(app.camera.zoom, app.camera.viewWidth, app.camera.viewHeight);
        player.x += touch.camera.offset.x;
        player.y += touch.camera.offset.y;
    }
    app.camera.x = std::round(player.x * app.camera.zoom) / app.camera.zoom;
    app.camera.y = std::round(player.y * app.camera.zoom) / app.camera.zoom;
}

// Build visibility around the player while covering the entire panned viewport.
inline Camera sightCamera(const App& app)
{
    Camera sight = app.camera;
    if (cameraEnabled(app) && touch.camera.panned()) {
        const auto& player = touch.camera.follow;
        sight.viewWidth += static_cast<int>(std::ceil(2 * std::abs(sight.x - player.x) * sight.zoom));
        sight.viewHeight += static_cast<int>(std::ceil(2 * std::abs(sight.y - player.y) * sight.zoom));
        sight.x = player.x;
        sight.y = player.y;
    }
    return sight;
}

inline float buttonSize(const App& app)
{
    const float density = std::max(1.0f, SDL_GetWindowDisplayScale(app.window));
    return std::min({std::max(48.0f * density, app.camera.viewHeight * 0.13f),
                     app.camera.viewWidth / 8.4f, app.camera.viewHeight / 6.2f});
}

inline SDL_FRect stickBounds(const App& app)
{
    const float size = buttonSize(app);
    return {size * 0.28f, app.camera.viewHeight - size * 3.34f, size * 1.55f, size * 1.55f};
}

inline constexpr std::array labels{"1", "2", "3", "4", "5", "Attack", "Set", "HP", "MP", "Bag", "Book", "Menu", "Jump", "Item", "Center", "Map"};
inline constexpr int itemButton = 13;
inline constexpr int recenterButton = 14;
inline constexpr int mapButton = 15;

inline SDL_FRect buttonBounds(const App& app, int index)
{
    const float size = buttonSize(app);
    const float step = size * 1.06f;
    const float margin = size * 0.19f;
    const float legacy = nativeHudScale(app.camera.viewWidth, app.camera.viewHeight, maxZoom);
    if (index >= 9) {
        // Coordinates count back from the top-right corner. Keep all tiles clear of the
        // spell grid, including Center when a pan makes it visible.
        constexpr std::array<SDL_Point, 7> wide{{
            {3, 0}, {2, 0}, {0, 0}, {1, 1}, {0, 1}, {2, 1}, {1, 0},
        }}; // Bag Book Map Menu / Center Jump Item
        constexpr std::array<SDL_Point, 7> compact{{
            {2, 0}, {1, 0}, {0, 0}, {2, 1}, {0, 1}, {0, 2}, {1, 1},
        }}; // Bag Book Menu / Jump Map Item / Center
        const bool fitsWide = app.camera.viewWidth - 563.0f * legacy >= 4 * step + margin;
        const auto cell = (fitsWide ? wide : compact)[static_cast<std::size_t>(index - 9)];
        return {app.camera.viewWidth - margin - size - cell.x * step, margin + cell.y * step, size, size};
    }
    const float right = app.camera.viewWidth - margin - 91.0f * legacy - size;
    const float bottom = app.camera.viewHeight - size * 1.28f;
    return {right - (2 - index % 3) * step, bottom - (2 - index / 3) * step, size, size};
}

inline bool contains(SDL_FRect box, SDL_FPoint point) { return SDL_PointInRectFloat(&point, &box); }

inline bool containsStick(const App& app, SDL_FPoint point)
{
    const auto box = stickBounds(app);
    return distance(point, {box.x + box.w * 0.5f, box.y + box.h * 0.5f}) <= box.w * 0.5f;
}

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

inline void fire(App& app, int slot, std::optional<SDL_FPoint> manual,
                 std::optional<std::uint16_t> manualCreature = std::nullopt)
{
    auto& client = app.live->client();
    const auto position = client.position();
    if (!position) return;
    const pad::WorldPoint from{static_cast<float>(position->first), static_cast<float>(position->second)};
    const pad::StickVec aim{touch.direction.x, touch.direction.y};
    const auto& candidates = app.padPlay.enemies;
    pad::Targeter picker;
    const auto id = manual ? manualCreature :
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
    touch.combatAim = true;
    if (slot == 5) touch.attack = true;
    else castSlot(app, static_cast<std::size_t>(slot));
}

inline pad::SpellAim slotAim(const App& app, int index)
{
    if (index == 5) return pad::SpellAim::Creature;
    const auto slot = app.bars.current()[static_cast<std::size_t>(index)];
    if (!slot.id) return pad::SpellAim::Self;
    if (isWarrior(app)) return pad::abilityAim(slot.id);
    return pad::spellAim(nox::client::spellFlags(app.things, slot.id), slot.target);
}

inline void runButton(App& app, int index, SDL_FPoint point)
{
    if (index == recenterButton) {
        touch.camera.recenter();
        return;
    }
    if (index == mapButton) {
        liveControls(app, {"ToggleMap"});
        return;
    }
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
            touch.worldTap = worldPoint(app, point);
            touch.worldTapSlot = index;
        } else if (touch.tapMovement && slotAim(app, index) != pad::SpellAim::Self) {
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
        mouse.motion.which = SDL_TOUCH_MOUSEID;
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
        mouse.button.which = SDL_TOUCH_MOUSEID;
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

inline bool cameraFinger(App& app, const SDL_TouchFingerEvent& event, SDL_FPoint point, bool eligible)
{
    auto& camera = touch.camera;
    auto& first = camera.fingers[0];
    auto& second = camera.fingers[1];
    const float slop = 8.0f * std::max(1.0f, SDL_GetWindowDisplayScale(app.window));
    for (auto& contact : camera.fingers) {
        if (!contact || contact->id != event.fingerID) continue;
        contact->point = point;
        contact->dragged |= distance(contact->start, point) >= slop;
        if (!controlsVisible(app)) {
            if (camera.pinch && camera.pinch->moving) saveZoom();
            camera.pinch.reset();
            camera.consumed = true;
        }
        if (event.type != SDL_EVENT_FINGER_CANCELED && controlsVisible(app)) {
            camera.update(viewZoom(app), app.camera.viewWidth, app.camera.viewHeight, slop);
        }
        if (event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED) {
            if (!camera.consumed && !contact->dragged && eligible && event.type == SDL_EVENT_FINGER_UP) {
                touch.worldTap = worldPoint(app, point);
                touch.worldTapSlot = std::exchange(touch.pendingSlot, std::nullopt);
            }
            if (camera.pinch && camera.pinch->moving) saveZoom();
            camera.pinch.reset();
            contact.reset();
            if (!first && !second) camera.clearFingers();
        }
        return true;
    }
    if (camera.consumed) return true;
    if (event.type != SDL_EVENT_FINGER_DOWN || !eligible) return false;
    if (!first) {
        first = CameraTouch::Finger{event.fingerID, point, point};
    } else if (!touch.pointer && !touch.stick && !touch.action) {
        second = CameraTouch::Finger{event.fingerID, point, point};
        const auto center = midpoint(first->point, point);
        camera.pinch = CameraTouch::Pinch{
            worldPoint(app, center), center, std::max(distance(first->point, point), slop), camera.zoom,
        };
        camera.consumed = true;
        touch.worldTap.reset();
        touch.worldTapSlot.reset();
    }
    return true;
}

inline void resolveWorldTap(App& app)
{
    if (!touch.worldTap) return;
    const auto target = *std::exchange(touch.worldTap, std::nullopt);
    const auto action = std::exchange(touch.worldTapSlot, std::nullopt);
    if (!controlsVisible(app)) return;
    if (action) {
        fire(app, *action, target, slotAim(app, *action) == pad::SpellAim::Creature ? app.hovered : std::nullopt);
        return;
    }
    const auto hand = handCursor(app, app.cursorHovered, app.cursorUseable ? &*app.cursorUseable : nullptr);
    if (hand == CursorType::Use) {
        useWithHand(app, app.cursorUseable ? std::optional{app.cursorUseable->extent} : std::nullopt,
                    app.cursorHovered);
    } else if ((hand == CursorType::Talk || hand == CursorType::Trade) && app.cursorHovered) {
        talkOrTrade(app, hand == CursorType::Talk, *app.cursorHovered);
    } else if ((hand == CursorType::Pickup || hand == CursorType::Caution) && app.cursorHovered) {
        tryPickup(app, *app.cursorHovered);
    } else if (touch.tapMovement) {
        dismissPanels(app);
        touch.destination = target;
        touch.camera.recenter();
    } else {
        fire(app, 5, target);
    }
}

inline void noteMouseInput(App& app, const SDL_Event& event)
{
    SDL_MouseID device;
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        if (event.motion.xrel == 0 && event.motion.yrel == 0) return;
        device = event.motion.which;
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        device = event.button.which;
    } else {
        return;
    }
    if (device == SDL_TOUCH_MOUSEID || device == SDL_PEN_MOUSEID ||
        device == pad::GamepadManager::kPadMouse || app.pads.padInUse()) return;

    touch.mouseAiming = true;
    touch.destination.reset();
    touch.pendingSlot.reset();
    app.testMouse.reset();
}

inline bool handleTouch(App& app, const SDL_Event& event)
{
    noteMouseInput(app, event);
    if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
        touch.background = true;
        if (app.audio) app.audio->setActivityAudioPaused(true);
    }
    if (event.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        touch.background = false;
        if (app.audio && !touch.resumeRequired) app.audio->setActivityAudioPaused(false);
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
        if (touch.camera.pinch && touch.camera.pinch->moving) saveZoom();
        touch.camera.clearFingers();
        touch.camera.recenter();
        touch.worldTap.reset();
        touch.worldTapSlot.reset();
        touch.stick.reset();
        touch.pointer.reset();
        touch.action.reset();
        touch.destination.reset();
        touch.pendingSlot.reset();
        touch.attack = false;
        touch.combatAim = false;
        touch.mouseAiming = false;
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
    if (finger.touchID == SDL_MOUSE_TOUCHID) return false;
    touch.mouseAiming = false;
    int width = 0, height = 0;
    SDL_GetWindowSize(app.window, &width, &height);
    const SDL_FPoint raw{finger.x * width, finger.y * height};
    SDL_FPoint point = raw;
    const bool inside = contains(app.gameArea, {raw.x * app.pixelDensity, raw.y * app.pixelDensity});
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

    const auto& view = app.camera;
    const bool panel = (app.inventory && app.inventory->contains(point.x, point.y, view.viewWidth, view.viewHeight)) ||
                       (app.book && app.book->contains(point.x, point.y, view.viewWidth, view.viewHeight));
    bool onPlayfield = inside && controlsVisible(app) && cameraEnabled(app) && !panel;
    if (onPlayfield && app.hud && gameHudShown(app)) {
        const auto& client = app.live->client();
        onPlayfield = !app.hud->hit(client.world(), client.netCode(), quickbarState(app), point.x, point.y,
                              view.viewWidth, view.viewHeight) &&
                !(app.summon && app.summon->contains(point.x, point.y, view.viewWidth, view.viewHeight));
    }
    if (onPlayfield) {
        onPlayfield = touch.tapMovement || !containsStick(app, point);
        for (int index = 0; onPlayfield && index < static_cast<int>(labels.size()); ++index) {
            if (index != recenterButton || touch.camera.panned()) onPlayfield = !contains(buttonBounds(app, index), point);
        }
    }
    if (cameraFinger(app, finger, point, onPlayfield)) return true;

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
    if (!down || !inside) return true;

    if (controlsVisible(app)) {
        if (!touch.tapMovement && !touch.stick && containsStick(app, point)) {
            touch.stick = id;
            touch.stickVector = {};
            touch.stickMoving = false;
            return true;
        }
        for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
            if (i == recenterButton && !touch.camera.panned()) continue;
            if (!touch.action && contains(buttonBounds(app, i), point)) {
                touch.action = id;
                touch.actionIndex = i;
                touch.actionStart = point;
                touch.dragged = false;
                return true;
            }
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
    if (touch.mouseAiming) return fallback;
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
        if (!touch.stickMoving) {
            touch.camera.recenter();
            dismissPanels(app);
        }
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
    if (!touch.combatAim) {
        // The local server uses cursor distance to choose between walking and running.
        const float reach = touch.stick ? pad::stickReach(length / (stickBounds(app).w * 0.5f)) : length;
        client.setCursor(static_cast<int>(pos->first + touch.direction.x * reach),
                         static_cast<int>(pos->second + touch.direction.y * reach));
        client.setCursorSprite(std::nullopt);
    }
    client.move(pick::facing(0, 0, way.x, way.y, std::nullopt));
    return PadSteer::Moves;
}

inline void drawTouch(const App& app)
{
    if ((!controlsVisible(app) && !touch.resumeRequired) || !app.font) return;
    SDL_SetRenderDrawBlendMode(app.renderer, SDL_BLENDMODE_BLEND);
    const auto label = [&](SDL_FRect box, std::string_view value, float y, float fraction, bool dim) {
        const int pixels = std::max(12, static_cast<int>(box.h * fraction));
        const float width = app.font->measure(value, pixels);
        const SDL_Color shade = dim ? SDL_Color{172, 158, 138, 240} : SDL_Color{252, 228, 183, 255};
        app.font->draw(value, box.x + (box.w - width) * 0.5f, box.y + box.h * y, pixels, shade);
    };
    if (touch.resumeRequired) {
        const float size = buttonSize(app);
        const SDL_FRect box{app.camera.viewWidth * 0.5f - 1.45f * size, app.camera.viewHeight * 0.47f,
                            2.9f * size, size};
        art::tile(app.renderer, box, art::State::Selected);
        label(box, "Tap to resume", 0.34f, 0.25f, false);
        return;
    }
    if (!touch.tapMovement) art::stick(app.renderer, stickBounds(app), touch.stickVector, touch.stick.has_value());
    const auto& self = app.live->client().world().self();
    const auto* bottles = quickbarState(app).bottles;
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        if (i == recenterButton && !touch.camera.panned()) continue;
        const auto box = buttonBounds(app, i);
        const auto slot = i < 5 ? app.bars.current()[static_cast<std::size_t>(i)].id : 0;
        const bool itemAssigned = i == itemButton && touch.itemShortcut != 0;
        const bool unavailable = (slot && isWarrior(app) && slot < self.abilityReady.size() && !self.abilityReady[slot]) ||
                                 (bottles && (i == 7 || i == 8) && bottles->count(i - 7) == 0);
        const bool selected = touch.pendingSlot == i || (i == 9 && app.inventory && app.inventory->isOpen()) ||
                              (i == 10 && app.book && app.book->isOpen()) ||
                              (i == mapButton && app.minimap && app.minimap->shown());
        const auto state = touch.action && touch.actionIndex == i ? art::State::Pressed :
                           selected ? art::State::Selected : unavailable ? art::State::Unavailable :
                           i < 5 && !slot ? art::State::Empty : art::State::Ready;
        art::tile(app.renderer, box, state, i == 5);
        if (i < 5 && !slot) label(box, labels[i], 0.35f, 0.24f, true);
        if (i >= 5 && !itemAssigned) {
            const SDL_FColor ink = unavailable ? art::dim : i == 7 ? SDL_FColor{.98f, .52f, .41f, 1} :
                                  i == 8 ? SDL_FColor{.54f, .77f, 1, 1} : art::parchment;
            art::icon(app.renderer, {box.x + box.w * .18f, box.y + box.h * .05f,
                      box.w * .64f, box.h * .64f}, i, ink);
            const std::string set = i == 6 ? "Set " + std::to_string(app.bars.row + 1) : "";
            label(box, i == 6 ? std::string_view(set) : labels[i], .70f, .18f, unavailable);
        }
        if (itemAssigned && app.inventory) {
            const float scale = baseHudScale(app.camera.viewWidth, app.camera.viewHeight);
            app.inventory->drawItem(app.renderer, touch.itemShortcut, {0xFF, 0xFF, 0xFF, 0xFF},
                                    (box.x + box.w * 0.5f) / scale, (box.y + box.h * 0.5f) / scale, scale);
        }
        if (slot && app.hud && app.sprites) {
            const auto ref = app.hud->icon(slot, isWarrior(app));
            if (const Sprite* sprite = ref ? app.sprites->get(*ref) : nullptr; sprite && sprite->width && sprite->height) {
                const float scale = std::min(box.w * 0.58f / sprite->width, box.h * 0.58f / sprite->height);
                const float width = sprite->width * scale, height = sprite->height * scale;
                drawSprite(app.renderer, *sprite, nullptr,
                           {box.x + (box.w - width) * 0.5f, box.y + (box.h - height) * 0.5f, width, height});
            }
            if (unavailable) {
                SDL_SetRenderDrawColor(app.renderer, 19, 17, 14, 115);
                const auto veil = art::inset(box, box.w * 0.12f);
                SDL_RenderFillRect(app.renderer, &veil);
            }
        }
    }
}

} // namespace noxsdl::android
