#pragma once

#include "app.hpp"
#include "android_camera.hpp"
#include "android_ui_zoom.hpp"
#include "android_touch_art.hpp"
#include "android_touch_layout.hpp"
#include "backend_hooks.hpp"
#include "cursor_pick.hpp"

#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>

namespace noxsdl {
void castArmed(App& app, App::Armed action);
std::uint64_t spellAimHoldMs(const App& app, std::uint32_t spell);
}

namespace noxsdl::android {

constexpr std::uint32_t atLocationSpellFlag = 0x8u;

enum class TouchMenu { None, ClearItem, Use };

struct UseTarget {
    CursorType hand;
    std::optional<std::uint16_t> drawable;
    std::uint32_t extent = 0;
    std::uint16_t type = 0;
    float reach = 0;
    std::string label;

    bool sameTarget(const UseTarget& other) const
    {
        return drawable == other.drawable && extent == other.extent && type == other.type && hand == other.hand;
    }
};

struct Magnifier {
    struct Finger {
        SDL_FingerID id;
        SDL_FPoint start;
        SDL_FPoint point;
        bool inPreview;
        bool moved = false;
    };

    struct Pinch {
        float distance;
        float zoom;
    };

    static constexpr float defaultZoom = 3.0f;
    static constexpr float minZoom = 1.0f;
    static constexpr float maxZoom = 8.0f;

    std::optional<SDL_FPoint> point;
    std::array<std::optional<Finger>, 2> fingers;
    std::optional<Pinch> pinch;
    std::optional<SDL_FingerID> npcButton;
    float zoom = defaultZoom;
    std::vector<SDL_FingerID> contacts;
    SDL_Texture* crop = nullptr;

    void close()
    {
        point.reset();
        fingers = {};
        pinch.reset();
    }
};

struct TouchState {
    struct TargetRelease {
        App::Armed action;
        SDL_FPoint point;
    };

    struct CastAim {
        SDL_FPoint point;
        std::optional<std::uint16_t> sprite;
        std::uint64_t until;
    };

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
    float actionSize = 0;
    std::uint64_t actionStarted = 0;
    bool itemHeld = false;
    bool inventoryButtons = false;
    TouchMenu menu = TouchMenu::None;
    std::optional<SDL_FingerID> menuFinger;
    int menuRow = -1;
    std::size_t menuPage = 0;
    bool useRequested = false;
    std::optional<UseTarget> chosenUse;
    std::vector<std::uint16_t> nearbyDrawables;
    std::vector<UseTarget> useOptions;
    bool dragged = false;
    std::optional<int> pendingSlot;
    std::optional<SDL_FingerID> aimFinger;
    std::optional<SDL_FPoint> aimPoint;
    std::optional<TargetRelease> targetRelease;
    std::optional<CastAim> castAim;
    std::optional<SDL_FPoint> destination;
    bool tapMovement = false;
    bool mouseAiming = false;
    bool closePanels = true;
    bool attack = false;
    bool combatAim = false;
    bool resumeRequired = false;
    bool background = false;
    CameraTouch camera;
    Magnifier magnifier;
    const LiveSession* cameraSession = nullptr;
    std::uint32_t cameraMap = 0;
    std::optional<SDL_FPoint> worldTap;
    std::optional<int> worldTapSlot;
};

inline TouchState touch;

struct TouchLayoutEditor {
    std::optional<TouchPositions> draft;
    std::optional<SDL_FingerID> finger;
    std::optional<std::size_t> cluster;
    TouchPositions beforeDrag;
    SDL_FPoint grab{};
    int command = -1;
    bool saveFailed = false;

    void endContact()
    {
        finger.reset();
        cluster.reset();
        command = -1;
    }

    void cancelContact()
    {
        if (cluster) draft = beforeDrag;
        endContact();
    }
};

inline TouchLayoutEditor touchEditor;
inline TouchPositions savedTouchPositions;
inline TouchBoxes defaultTouchBoxes;
inline TouchBoxes touchBoxes;
inline SDL_FRect touchSafeArea{};

inline auto touchLayoutPath()
{
    return backend::settingsDirectory({}) / "touch-layout";
}

inline TouchPositions loadTouchPositions()
{
    std::ifstream input(touchLayoutPath());
    int version = 0;
    if (!(input >> version) || version != 1) return {};
    TouchPositions positions;
    for (auto& position : positions) {
        SDL_FPoint value{};
        if (!(input >> value.x >> value.y)) return {};
        if (value.x == -1 && value.y == -1) continue;
        if (!(value.x >= 0 && value.x <= 1 && value.y >= 0 && value.y <= 1)) return {};
        position = value;
    }
    return positions;
}

inline bool saveTouchPositions(const TouchPositions& positions)
{
    const auto path = touchLayoutPath();
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream output(temporary);
    output << "1\n" << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (const auto& position : positions) {
        const auto value = position.value_or(SDL_FPoint{-1, -1});
        output << value.x << ' ' << value.y << '\n';
    }
    output.close();
    if (!output) return false;
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    return !error;
}

inline void dismissTouchMenus()
{
    touch.inventoryButtons = false;
    touch.menu = TouchMenu::None;
    touch.menuPage = 0;
    touch.useRequested = false;
    touch.chosenUse.reset();
    touch.useOptions.clear();
}

inline void loadTouchSettings()
{
    savedTouchPositions = loadTouchPositions();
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

inline void setItemShortcut(App& app, std::uint16_t type)
{
    const auto path = backend::settingsDirectory({}) / "item-shortcut";
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream output(temporary);
    output << type << '\n';
    output.close();
    std::error_code error;
    if (output) std::filesystem::rename(temporary, path, error);
    if (!output || error) {
        centredMessage(app, "Could not save the item shortcut.");
        return;
    }
    touch.itemShortcut = type;
}

inline bool cameraEnabled(const App& app)
{
    return app.live && !app.view3d.active() && !app.replay;
}

inline bool cameraZoomChanged() { return touch.camera.zoom != 1.0f; }

inline bool npcInteractionOpen(const App& app)
{
    return app.tradeScreens && (app.tradeScreens->dialogOpen() || app.tradeScreens->shopOpen());
}

inline bool magnifierAvailable(const App& app)
{
    return app.live && app.view && app.hud && app.font && playing(app.live->client()) &&
           !app.joinWaiting && !touch.resumeRequired && !(app.movie && app.movie->active()) &&
           app.camera.viewWidth > 0 && app.camera.viewHeight > 0 &&
           (npcInteractionOpen(app) || (controlsVisible(app) && cameraEnabled(app) && cameraZoomChanged()));
}

inline bool magnifierActive(const App& app)
{
    auto& magnifier = touch.magnifier;
    if (magnifier.point && !magnifierAvailable(app)) magnifier.close();
    return magnifier.point.has_value();
}

inline void cancelTouchTarget(App& app)
{
    app.armed.reset();
    touch.aimFinger.reset();
    touch.aimPoint.reset();
}

inline void syncCamera(App& app)
{
    if (touch.cameraSession == app.live.get() && touch.cameraMap == app.liveMapLoads) return;
    touchEditor = {};
    if (touch.camera.pinch && touch.camera.pinch->moving) saveZoom();
    touch.camera.clearFingers();
    touch.camera.recenter();
    touch.magnifier.close();
    if (touch.magnifier.npcButton) {
        touch.magnifier.contacts.push_back(*touch.magnifier.npcButton);
        touch.magnifier.npcButton.reset();
    }
    touch.worldTap.reset();
    touch.worldTapSlot.reset();
    cancelTouchTarget(app);
    touch.targetRelease.reset();
    touch.castAim.reset();
    touch.destination.reset();
    touch.pendingSlot.reset();
    dismissTouchMenus();
    touch.menuFinger.reset();
    touch.action.reset();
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

inline float touchDisplayScale(const App& app)
{
    return std::max(1.0f, SDL_GetWindowDisplayScale(app.window));
}

inline float buttonSize(const App& app)
{
    return std::min({std::max(48.0f * touchDisplayScale(app), app.camera.viewHeight * 0.13f),
                     app.camera.viewWidth / 8.4f,
                     app.camera.viewHeight / (cameraEnabled(app) && cameraZoomChanged() ? 6.8f : 6.2f)});
}

inline SDL_FRect defaultStickBounds(const App& app)
{
    const float size = buttonSize(app);
    return {size * 0.28f, app.camera.viewHeight - size * 3.34f, size * 1.55f, size * 1.55f};
}

inline constexpr std::array labels{
    "1", "2", "3", "4", "5", "Attack", "Set", "HP", "MP", "Inv", "Use", "Menu",
    "Jump", "Item", "Center", "Map", "Bag", "Book", "1×", "Magnify",
};
inline constexpr int invButton = 9;
inline constexpr int useButton = 10;
inline constexpr int menuButton = 11;
inline constexpr int itemButton = 13;
inline constexpr int recenterButton = 14;
inline constexpr int mapButton = 15;
inline constexpr int bagButton = 16;
inline constexpr int bookButton = 17;
inline constexpr int resetZoomButton = 18;
inline constexpr int magnifyButton = 19;
inline constexpr std::uint64_t itemHoldMs = 550;
inline constexpr std::size_t usePageSize = 5;

inline SDL_FRect inGameButtonBounds(const App& app, int index)
{
    const float size = buttonSize(app);
    const float step = size * 1.06f;
    const float margin = size * 0.19f;
    const float legacy = nativeHudScale(app.camera.viewWidth, app.camera.viewHeight, maxZoom);
    if (index >= 9) {
        // Columns count left from the top-right corner.
        constexpr std::array<SDL_Point, 11> wide{{
            {3, 0}, {2, 0}, {0, 0}, {1, 1}, {0, 1}, {2, 1}, {1, 0}, {5, 0}, {4, 0},
            {3, 1}, {4, 1},
        }};
        constexpr std::array<SDL_Point, 11> compact{{
            {2, 0}, {1, 0}, {0, 0}, {2, 1}, {0, 1}, {0, 2}, {1, 1}, {4, 0}, {3, 0},
            {1, 2}, {2, 2},
        }};
        const bool zoomControls = cameraEnabled(app) && cameraZoomChanged();
        const bool fitsWide = app.camera.viewWidth - 563.0f * legacy >= (zoomControls ? 5 : 4) * step + margin;
        const auto cell = (fitsWide ? wide : compact)[static_cast<std::size_t>(index - 9)];
        return {app.camera.viewWidth - margin - size - cell.x * step, margin + cell.y * step, size, size};
    }
    const float right = app.camera.viewWidth - margin - 91.0f * legacy - size;
    const float bottom = app.camera.viewHeight - size * 1.28f;
    return {right - (2 - index % 3) * step, bottom - (2 - index / 3) * step, size, size};
}

inline TouchCluster buttonCluster(int index)
{
    return index < invButton ? CombatButtons : ShortcutButtons;
}

inline void applyTouchPositions()
{
    const auto& positions = touchEditor.draft ? *touchEditor.draft : savedTouchPositions;
    touchBoxes = placeTouchClusters(defaultTouchBoxes, touchSafeArea, positions).value_or(defaultTouchBoxes);
}

inline void layoutTouchControls(const App& app, SDL_Rect safe)
{
    const SDL_FRect localSafe{safe.x - app.gameArea.x, safe.y - app.gameArea.y,
                              static_cast<float>(safe.w), static_cast<float>(safe.h)};
    TouchBoxes defaults{defaultStickBounds(app), inGameButtonBounds(app, 0), inGameButtonBounds(app, invButton)};
    for (int index = 0; index < static_cast<int>(labels.size()); ++index) {
        const auto cluster = buttonCluster(index);
        defaults[cluster] = touchBoxUnion(defaults[cluster], inGameButtonBounds(app, index));
    }
    if (!SDL_RectsEqualFloat(&touchSafeArea, &localSafe) ||
        !std::ranges::equal(defaults, defaultTouchBoxes, [](const SDL_FRect& a, const SDL_FRect& b) {
            return SDL_RectsEqualFloat(&a, &b);
        })) {
        touchEditor.cancelContact();
        touch.stick.reset();
        touch.action.reset();
    }
    touchSafeArea = localSafe;
    defaultTouchBoxes = defaults;
    if (!app.live || !app.quitMenu || !app.quitMenu->isOpen()) touchEditor = {};
    applyTouchPositions();
}

inline SDL_FRect buttonBounds(const App& app, int index)
{
    const auto cluster = buttonCluster(index);
    return moveTouchBox(inGameButtonBounds(app, index),
                        {touchBoxes[cluster].x - defaultTouchBoxes[cluster].x,
                         touchBoxes[cluster].y - defaultTouchBoxes[cluster].y});
}

inline bool contains(SDL_FRect box, SDL_FPoint point) { return SDL_PointInRectFloat(&point, &box); }

inline void beginTouchLayout(App& app)
{
    touchEditor = {};
    touchEditor.draft = savedTouchPositions;
    touch.stick.reset();
    touch.action.reset();
    touch.pointer.reset();
    touch.camera.clearFingers();
    touch.pendingSlot.reset();
    touch.destination.reset();
    touch.worldTap.reset();
    touch.worldTapSlot.reset();
    cancelTouchTarget(app);
    touch.targetRelease.reset();
    touch.attack = false;
    touch.combatAim = false;
    touch.magnifier.close();
    dismissTouchMenus();
    if (app.input) app.input->releaseAll();
    if (app.inventory) app.inventory->cancelDrag();
    if (app.book) app.book->cancelDrag();
    applyTouchPositions();
}

inline constexpr std::array touchLayoutCommands{"Cancel", "Reset", "Save"};

inline SDL_FRect touchLayoutCommandBounds(const App& app, int command)
{
    const float height = 48.0f * touchDisplayScale(app);
    const float width = std::min(height * 1.75f, touchSafeArea.w * 0.3f);
    const float step = width * 1.08f;
    return {touchSafeArea.x + (touchSafeArea.w - width) * 0.5f + (command - 1) * step,
            touchSafeArea.y + height * 0.15f, width, height};
}

inline int touchLayoutCommandAt(const App& app, SDL_FPoint point)
{
    for (int i = 0; i < static_cast<int>(touchLayoutCommands.size()); ++i) {
        if (contains(touchLayoutCommandBounds(app, i), point)) return i;
    }
    return -1;
}

inline void closeTouchLayout()
{
    touchEditor = {};
    applyTouchPositions();
}

inline void handleTouchLayoutFinger(const App& app, const SDL_TouchFingerEvent& event, SDL_FPoint point)
{
    if (event.type == SDL_EVENT_FINGER_DOWN && !touchEditor.finger) {
        touchEditor.finger = event.fingerID;
        touchEditor.command = touchLayoutCommandAt(app, point);
        if (touchEditor.command >= 0) return;
        for (std::size_t i = 0; i < touchBoxes.size(); ++i) {
            const auto& box = touchBoxes[i];
            if (!contains(box, point)) continue;
            touchEditor.cluster = i;
            touchEditor.beforeDrag = *touchEditor.draft;
            touchEditor.grab = {point.x - box.x, point.y - box.y};
            break;
        }
        return;
    }
    if (touchEditor.finger != event.fingerID) return;
    if (event.type == SDL_EVENT_FINGER_CANCELED) {
        touchEditor.cancelContact();
        applyTouchPositions();
        return;
    }
    if (touchEditor.cluster) {
        const auto i = *touchEditor.cluster;
        auto candidate = *touchEditor.draft;
        if (!placeTouchClusters(defaultTouchBoxes, touchSafeArea, candidate)) candidate = {};
        const SDL_FPoint origin{point.x - touchEditor.grab.x, point.y - touchEditor.grab.y};
        candidate[i] = touchPosition(defaultTouchBoxes[i], touchSafeArea, origin);
        if (const auto boxes = placeTouchClusters(defaultTouchBoxes, touchSafeArea, candidate)) {
            touchEditor.draft = candidate;
            touchBoxes = *boxes;
        }
    }
    if (event.type != SDL_EVENT_FINGER_UP) return;
    const int command = touchEditor.command;
    touchEditor.endContact();
    if (command < 0 || command != touchLayoutCommandAt(app, point)) return;
    if (command == 0) {
        closeTouchLayout();
    } else if (command == 1) {
        touchEditor.draft = TouchPositions{};
        touchEditor.saveFailed = false;
        applyTouchPositions();
    } else if (saveTouchPositions(*touchEditor.draft)) {
        savedTouchPositions = *touchEditor.draft;
        closeTouchLayout();
    } else {
        touchEditor.saveFailed = true;
    }
}

inline bool buttonVisible(const App& app, int index)
{
    if (index == bagButton || index == bookButton) return touch.inventoryButtons;
    if (index == resetZoomButton) return cameraEnabled(app) && cameraZoomChanged();
    if (index == magnifyButton) return magnifierAvailable(app);
    return index != recenterButton || touch.camera.panned();
}

inline SDL_FRect magnifierBounds(const App& app)
{
    // Span the main button group, including the zoom row when it wraps.
    const auto inv = inGameButtonBounds(app, invButton);
    const auto use = inGameButtonBounds(app, useButton);
    const auto magnify = inGameButtonBounds(app, magnifyButton);
    const float left = std::floor(std::min({inv.x, use.x, magnify.x}));
    const float right = std::ceil(inGameButtonBounds(app, menuButton).x + inv.w);
    const float top = std::floor(inv.y);
    const float bottom = std::ceil(magnify.y + magnify.h);
    return {left, top, right - left, bottom - top};
}

inline std::size_t menuChoices()
{
    if (touch.menu == TouchMenu::ClearItem) return 1;
    if (touch.menu != TouchMenu::Use) return 0;
    return std::min(usePageSize, touch.useOptions.size() - touch.menuPage);
}

inline std::size_t menuRows()
{
    return menuChoices() + (touch.menu == TouchMenu::Use && touch.useOptions.size() > usePageSize);
}

inline SDL_FRect menuBounds(const App& app, std::size_t row)
{
    const float size = buttonSize(app);
    const float width = std::min(size * 4.3f, app.camera.viewWidth - size * 0.4f);
    const float height = size * 0.68f;
    const float top = (app.camera.viewHeight - menuRows() * height) * 0.5f;
    return {(app.camera.viewWidth - width) * 0.5f, top + row * height, width, height - size * 0.04f};
}

inline int menuRowAt(const App& app, SDL_FPoint point)
{
    for (std::size_t row = 0; row < menuRows(); ++row) {
        if (contains(menuBounds(app, row), point)) return static_cast<int>(row);
    }
    return -1;
}

inline void openItemMenu()
{
    touch.itemHeld = true;
    touch.menu = TouchMenu::ClearItem;
    touch.menuPage = 0;
}

inline void updateTouchMenus(const App& app)
{
    if (!controlsVisible(app) || touch.resumeRequired) {
        dismissTouchMenus();
    } else if (touch.action && touch.actionIndex == itemButton && touch.itemShortcut &&
               !touch.itemHeld && !touch.dragged && SDL_GetTicks() - touch.actionStarted >= itemHoldMs) {
        openItemMenu();
    }
}

inline bool containsStick(SDL_FPoint point)
{
    const auto box = touchBoxes[MoveStick];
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

inline bool castAimActive()
{
    return touch.castAim && SDL_GetTicks() < touch.castAim->until;
}

inline void setCombatCursor(App& app, SDL_FPoint point, std::optional<std::uint16_t> sprite)
{
    auto& client = app.live->client();
    client.setCursor(static_cast<int>(point.x), static_cast<int>(point.y));
    client.setCursorSprite(sprite);
    touch.combatAim = true;
}

inline void fire(App& app, int slot, std::optional<SDL_FPoint> manual,
                 std::optional<std::uint16_t> manualCreature = std::nullopt)
{
    if (castAimActive()) return;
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
    setCombatCursor(app, point, id);
    client.face(pick::facing(from.x, from.y, point.x, point.y, std::nullopt));
    if (slot == 5) touch.attack = true;
    else {
        client.flushCursor();
        castSlot(app, static_cast<std::size_t>(slot));
    }
}

inline std::uint32_t locationSpell(const App& app, int index)
{
    if (index >= 5 || isWarrior(app)) return 0;
    const auto id = app.bars.current()[static_cast<std::size_t>(index)].id;
    if (!id || nox::client::isModAbility(id) || nox::client::isTaggedAbility(id)) return 0;
    // The same at-location flag the quickbar uses for spells in a placed trap.
    return (nox::client::spellFlags(app.things, id) & atLocationSpellFlag) ? id : 0;
}

inline pad::SpellAim slotAim(const App& app, int index)
{
    if (index == 5) return pad::SpellAim::Creature;
    const auto slot = app.bars.current()[static_cast<std::size_t>(index)];
    if (!slot.id) return pad::SpellAim::Self;
    if (isWarrior(app)) return pad::abilityAim(slot.id);
    return pad::spellAim(nox::client::spellFlags(app.things, slot.id), slot.target);
}

inline bool pickupHand(CursorType hand)
{
    return hand == CursorType::Pickup || hand == CursorType::Caution;
}

inline void interactWith(App& app, CursorType hand, std::optional<std::uint16_t> drawable,
                         std::optional<std::uint32_t> extent)
{
    if (hand == CursorType::Use) useWithHand(app, extent, drawable);
    else if (pickupHand(hand) && drawable) tryPickup(app, *drawable);
    else if ((hand == CursorType::Talk || hand == CursorType::Trade) && drawable) {
        talkOrTrade(app, hand == CursorType::Talk, *drawable);
    }
}

inline std::string useLabel(App& app, CursorType hand, const TypeArt& art)
{
    std::string name;
    if (const auto* thing = app.things.findThing(art.name)) name = prettyName(*thing, app.strings.get());
    if (name.empty()) {
        for (const unsigned char c : art.name) {
            if (std::isupper(c) && !name.empty() && std::islower(static_cast<unsigned char>(name.back()))) {
                name += ' ';
            }
            name += static_cast<char>(c);
        }
    }
    if (pickupHand(hand)) return "Pick up " + name;
    if (hand == CursorType::Talk) return "Talk to " + name;
    if (hand == CursorType::Trade) return "Trade with " + name;
    return "Use " + name;
}

inline bool checkingUse()
{
    return touch.useRequested || touch.chosenUse.has_value();
}

inline void resolveUse(App& app, const SightMap* sight, const std::set<std::uint32_t>& liveCodes)
{
    if (!checkingUse()) return;
    const auto selected = std::exchange(touch.chosenUse, std::nullopt);
    touch.useRequested = false;
    if (!controlsVisible(app) || touch.resumeRequired || (sight && sight->polygon().size() < 3)) return;

    const auto& client = app.live->client();
    const auto self = app.anchors.find(client.netCode());
    if (self == app.anchors.end()) return;
    std::vector<UseTarget> options;
    const auto add = [&](CursorType hand, std::optional<std::uint16_t> drawable, std::uint32_t extent,
                         std::uint16_t type, float x, float y, const TypeArt& art) {
        UseTarget target{hand, drawable, extent, type, std::hypot(x - self->second.x, y - self->second.y), {}};
        if (!selected || selected->sameTarget(target)) {
            if (!selected) target.label = useLabel(app, hand, art);
            options.push_back(std::move(target));
        }
    };
    for (const auto code : touch.nearbyDrawables) {
        const auto* d = client.world().drawable(code);
        const auto* art = d ? app.art->get(d->typeId) : nullptr;
        const auto at = app.anchors.find(code);
        if (!art || at == app.anchors.end()) continue;
        const auto& p = at->second;
        if (sight && !sight->drawableSeen(*art, SightMap::liveKey(code), p.x, p.y, p.z,
                                          d->special.value_or(0), d->drawn)) continue;
        const auto hand = handCursor(app, code, nullptr);
        if (hand && (pickupHand(*hand) || *hand == CursorType::Talk ||
                     *hand == CursorType::Trade || *hand == CursorType::Use)) {
            add(*hand, code, 0, d->typeId, p.x, p.y, *art);
        }
    }
    app.view->useablesNear(self->second.x, self->second.y, 80.0f, sight, [&](const MapView::Useable& target) {
        if (liveCodes.contains(target.extent)) return;
        if (handCursor(app, std::nullopt, &target) == CursorType::Use) {
            add(CursorType::Use, std::nullopt, target.extent, 0, target.x, target.y, *target.art);
        }
    });
    if (options.empty()) {
        centredMessage(app, selected ? "That target is no longer in reach." : "Nothing nearby to use.");
    } else if (options.size() == 1 || selected) {
        const auto& target = options.front();
        interactWith(app, target.hand, target.drawable,
                     target.drawable ? std::nullopt : std::optional{target.extent});
    } else {
        std::ranges::stable_sort(options, {}, &UseTarget::reach);
        touch.useOptions = std::move(options);
        touch.menuPage = 0;
        touch.menu = TouchMenu::Use;
    }
}

inline bool handleMenuFinger(App& app, SDL_FingerID id, SDL_FPoint point, bool down, bool release, bool cancelled)
{
    if (touch.menuFinger == id) {
        if (release) {
            touch.menuFinger.reset();
            const int row = std::exchange(touch.menuRow, -1);
            if (!cancelled && row >= 0 && row == menuRowAt(app, point)) {
                const auto choice = static_cast<std::size_t>(row);
                if (touch.menu == TouchMenu::ClearItem) {
                    dismissTouchMenus();
                    setItemShortcut(app, 0);
                } else if (choice < menuChoices()) {
                    auto selection = touch.useOptions[touch.menuPage + choice];
                    dismissTouchMenus();
                    touch.chosenUse = std::move(selection);
                } else {
                    touch.menuPage += usePageSize;
                    if (touch.menuPage >= touch.useOptions.size()) touch.menuPage = 0;
                }
            }
        }
        return true;
    }
    if (touch.menu == TouchMenu::None || !down) return false;
    if (!touch.menuFinger) {
        touch.menuFinger = id;
        touch.menuRow = menuRowAt(app, point);
        if (touch.menuRow < 0) dismissTouchMenus();
    }
    return true;
}

inline void openMagnifier(App& app)
{
    auto& magnifier = touch.magnifier;
    for (const auto& finger : touch.camera.fingers) {
        if (finger) magnifier.contacts.push_back(finger->id);
    }
    if (touch.stick) magnifier.contacts.push_back(*touch.stick);
    if (touch.pointer) {
        magnifier.contacts.push_back(*touch.pointer);
        if (app.input) app.input->releaseAll();
        if (app.inventory) app.inventory->cancelDrag();
        if (app.book) app.book->cancelDrag();
    }
    if (app.tradeScreens) app.tradeScreens->cancelStockTouch();
    touch.camera.clearFingers();
    touch.stick.reset();
    touch.pointer.reset();
    touch.worldTap.reset();
    touch.worldTapSlot.reset();
    cancelTouchTarget(app);
    touch.targetRelease.reset();
    touch.destination.reset();
    touch.pendingSlot.reset();
    touch.attack = false;
    touch.combatAim = false;
    dismissTouchMenus();
    magnifier.point = SDL_FPoint{0.5f, 0.5f};
    magnifier.zoom = Magnifier::defaultZoom;
}

inline bool handleMagnifierFinger(const App& app, const SDL_TouchFingerEvent& finger, SDL_FPoint point, bool inside)
{
    auto& magnifier = touch.magnifier;
    const bool active = magnifierActive(app);
    const bool down = finger.type == SDL_EVENT_FINGER_DOWN;
    const bool released = finger.type == SDL_EVENT_FINGER_UP || finger.type == SDL_EVENT_FINGER_CANCELED;
    const auto id = finger.fingerID;
    if (!active) {
        if (released) return std::erase(magnifier.contacts, id) != 0;
        return std::ranges::find(magnifier.contacts, id) != magnifier.contacts.end();
    }
    auto& [first, second] = magnifier.fingers;
    const bool inPreview = inside && contains(magnifierBounds(app), point);
    const float slop = 8.0f * std::max(1.0f, SDL_GetWindowDisplayScale(app.window));
    if (down && inside) {
        magnifier.contacts.push_back(id);
        if (!first || !second) {
            (!first ? first : second) = Magnifier::Finger{id, point, point, inPreview};
            if (first && second) {
                magnifier.pinch = Magnifier::Pinch{
                    std::max(distance(first->point, second->point), slop), magnifier.zoom,
                };
            }
        }
    }

    for (auto& contact : magnifier.fingers) {
        if (!contact || contact->id != id) continue;
        if (finger.type != SDL_EVENT_FINGER_CANCELED) {
            contact->point = point;
            contact->moved |= distance(contact->start, point) >= slop;
            if (magnifier.pinch) {
                if (first && second) {
                    const auto& pinch = *magnifier.pinch;
                    const float spread = std::max(distance(first->point, second->point), slop);
                    magnifier.zoom = std::clamp(pinch.zoom * (spread / pinch.distance),
                                                Magnifier::minZoom, Magnifier::maxZoom);
                }
            } else if (!contact->inPreview) {
                magnifier.point = SDL_FPoint{
                    std::clamp(point.x / app.camera.viewWidth, 0.0f, 1.0f),
                    std::clamp(point.y / app.camera.viewHeight, 0.0f, 1.0f),
                };
            } else if (finger.type == SDL_EVENT_FINGER_UP && inPreview && !contact->moved) {
                magnifier.close();
            }
        }
        if (released) {
            contact.reset();
            if (!first && !second) magnifier.pinch.reset();
        }
        break;
    }
    if (released) std::erase(magnifier.contacts, id);
    return true;
}

inline bool handleNpcMagnifierButton(App& app, const SDL_TouchFingerEvent& finger, SDL_FPoint point, bool inside)
{
    auto& button = touch.magnifier.npcButton;
    const auto id = finger.fingerID;
    const bool overButton = npcInteractionOpen(app) && magnifierAvailable(app) && inside &&
                            contains(inGameButtonBounds(app, menuButton), point);
    if (button == id) {
        if (finger.type == SDL_EVENT_FINGER_UP || finger.type == SDL_EVENT_FINGER_CANCELED) {
            button.reset();
            if (finger.type == SDL_EVENT_FINGER_UP && overButton) openMagnifier(app);
        }
        return true;
    }
    if (!button && finger.type == SDL_EVENT_FINGER_DOWN && overButton) {
        button = id;
        return true;
    }
    return false;
}

inline void releaseTouchTarget(App& app, SDL_FPoint point)
{
    if (touch.targetRelease || castAimActive()) return;
    touch.targetRelease = TouchState::TargetRelease{*app.armed, worldPoint(app, point)};
    touch.worldTap.reset();
    touch.worldTapSlot.reset();
    cancelTouchTarget(app);
}

inline void runButton(App& app, int index, SDL_FPoint controlPoint, SDL_FPoint point, bool inside, bool onPlayfield)
{
    if (index == invButton) {
        touch.inventoryButtons = !touch.inventoryButtons;
        return;
    }
    if (index == useButton) {
        touch.useRequested = true;
        return;
    }
    if (index == bagButton || index == bookButton) {
        touch.inventoryButtons = false;
        liveControls(app, {index == bagButton ? "ToggleInventory" : "ToggleBook"});
        return;
    }
    if (index == recenterButton) {
        touch.camera.recenter();
        return;
    }
    if (index == resetZoomButton) {
        touch.camera.zoom = 1.0f;
        saveZoom();
        return;
    }
    if (index == magnifyButton) {
        openMagnifier(app);
        return;
    }
    if (index == mapButton) {
        liveControls(app, {"ToggleMap"});
        return;
    }
    if (index == itemButton) {
        if (!touch.itemShortcut || touch.dragged) return;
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
        const auto spell = cameraEnabled(app) ? locationSpell(app, index) : 0;
        if (touch.dragged && (!(spell ? onPlayfield : inside) ||
                              distance(controlPoint, touch.actionStart) < touch.actionSize * 0.3f)) return;
        const bool wasArmed = spell && app.armed && app.armed->id == spell && !app.armed->ability && !app.armed->trap;
        cancelTouchTarget(app);
        if (spell) {
            touch.pendingSlot.reset();
            if (!wasArmed || touch.dragged) {
                app.armed = App::Armed{spell, false};
                if (touch.dragged) releaseTouchTarget(app, point);
            }
            return;
        }
        if (touch.dragged) {
            touch.worldTap = worldPoint(app, point);
            touch.worldTapSlot = index;
        } else if (touch.tapMovement && slotAim(app, index) != pad::SpellAim::Self) {
            touch.pendingSlot = touch.pendingSlot == index ? std::nullopt : std::optional<int>(index);
        } else {
            fire(app, index, std::nullopt);
        }
        return;
    }
    constexpr std::array actions{"NextSpellSet", "QuickHealth", "QuickMana"};
    if (index == 6) {
        cancelTouchTarget(app);
        touch.pendingSlot.reset();
    }
    if (index <= 8) liveControls(app, {actions[static_cast<std::size_t>(index - 6)]});
    else liveControls(app, {index == menuButton ? "ToggleQuitMenu" : "Jump"});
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

inline bool targetFinger(App& app, const SDL_TouchFingerEvent& event, SDL_FPoint point, bool onPlayfield)
{
    if (touch.aimFinger == event.fingerID) {
        if (app.armed && onPlayfield && event.type != SDL_EVENT_FINGER_CANCELED) {
            touch.aimPoint = point;
            if (event.type == SDL_EVENT_FINGER_UP) releaseTouchTarget(app, point);
        }
        if (event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED) {
            touch.aimFinger.reset();
            touch.aimPoint.reset();
        }
        return true;
    }
    if (!onPlayfield || (!app.armed && !touch.targetRelease)) return false;
    if (app.armed && !touch.aimFinger && event.type == SDL_EVENT_FINGER_DOWN) {
        touch.pendingSlot.reset();
        touch.aimFinger = event.fingerID;
        touch.aimPoint = point;
    }
    return true;
}

inline bool drawTouchTarget(App& app)
{
    if (!app.cursor || !controlsVisible(app) || !cameraEnabled(app) || touch.mouseAiming || app.pads.padInUse() ||
        touch.resumeRequired || touchEditor.draft || touch.magnifier.point || (app.movie && app.movie->active())) {
        return false;
    }
    const bool dragging = touch.action && touch.dragged && locationSpell(app, touch.actionIndex);
    if (!app.armed && !dragging) return false;
    const auto point = touch.aimPoint.value_or(SDL_FPoint{app.camera.viewWidth * 0.5f, app.camera.viewHeight * 0.5f});
    app.cursor->draw(app.renderer, CursorType::Target, point.x, point.y, std::max(app.camera.zoom, 1.0f));
    return true;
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
    if (camera.consumed) return eligible;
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

inline std::optional<SDL_FPoint> touchPickPoint()
{
    if (touch.targetRelease) return touch.targetRelease->point;
    return touch.worldTap;
}

inline void resolveWorldTap(App& app)
{
    if (const auto release = std::exchange(touch.targetRelease, std::nullopt)) {
        if (!controlsVisible(app) || !cameraEnabled(app) || castAimActive()) return;
        const auto& [action, point] = *release;
        const auto flags = nox::client::spellFlags(app.things, action.id);
        const bool creature = !action.ability && !action.trap && !(flags & atLocationSpellFlag) &&
                              pad::spellAim(flags, false) == pad::SpellAim::Creature;
        const auto sprite = creature ? app.hovered : std::nullopt;
        setCombatCursor(app, point, sprite);
        auto& client = app.live->client();
        if (const auto position = client.position()) {
            client.face(pick::facing(position->first, position->second, point.x, point.y, std::nullopt));
        }
        client.flushCursor();
        if (!action.ability) {
            auto hold = spellAimHoldMs(app, action.id);
            if (action.trap) {
                const auto grace = spellAimHoldMs(app, 0);
                // Count each spell's chant and the delay before the next one, with one grace period.
                for (const auto spell : app.bars.trapCast()) {
                    hold += spellAimHoldMs(app, spell) - grace + 100;
                }
            }
            touch.castAim = TouchState::CastAim{point, sprite, SDL_GetTicks() + hold};
        }
        castArmed(app, action);
        return;
    }
    if (!touch.worldTap) return;
    const auto target = *std::exchange(touch.worldTap, std::nullopt);
    const auto action = std::exchange(touch.worldTapSlot, std::nullopt);
    if (!controlsVisible(app)) return;
    if (action) {
        fire(app, *action, target, slotAim(app, *action) == pad::SpellAim::Creature ? app.hovered : std::nullopt);
        return;
    }
    const auto hand = handCursor(app, app.cursorHovered, app.cursorUseable ? &*app.cursorUseable : nullptr);
    if (hand && (*hand == CursorType::Use ||
                 (app.cursorHovered && (pickupHand(*hand) || *hand == CursorType::Talk || *hand == CursorType::Trade)))) {
        interactWith(app, *hand, app.cursorHovered,
                     app.cursorUseable ? std::optional{app.cursorUseable->extent} : std::nullopt);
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
    touch.aimFinger.reset();
    touch.aimPoint.reset();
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
        touchEditor.cancelContact();
        applyTouchPositions();
        if (touch.camera.pinch && touch.camera.pinch->moving) saveZoom();
        touch.camera.clearFingers();
        touch.camera.recenter();
        touch.magnifier.close();
        touch.magnifier.contacts.clear();
        touch.magnifier.npcButton.reset();
        touch.worldTap.reset();
        touch.worldTapSlot.reset();
        cancelTouchTarget(app);
        touch.targetRelease.reset();
        touch.castAim.reset();
        touch.stick.reset();
        touch.pointer.reset();
        touch.action.reset();
        touch.menuFinger.reset();
        dismissTouchMenus();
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
    if (touchEditor.draft) {
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && !event.key.repeat) {
            closeTouchLayout();
            return true;
        }
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
            event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            event.type == SDL_EVENT_MOUSE_BUTTON_UP || event.type == SDL_EVENT_MOUSE_WHEEL ||
            event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) return true;
    }
    if (event.type != SDL_EVENT_FINGER_DOWN && event.type != SDL_EVENT_FINGER_MOTION &&
        event.type != SDL_EVENT_FINGER_UP && event.type != SDL_EVENT_FINGER_CANCELED) return false;

    const auto& finger = event.tfinger;
    if (finger.touchID == SDL_MOUSE_TOUCHID) return touchEditor.draft.has_value();
    touch.mouseAiming = false;
    int width = 0, height = 0;
    SDL_GetWindowSize(app.window, &width, &height);
    const SDL_FPoint raw{finger.x * width, finger.y * height};
    const SDL_FPoint output{raw.x * app.pixelDensity, raw.y * app.pixelDensity};
    const SDL_FPoint controlPoint{output.x - app.gameArea.x, output.y - app.gameArea.y};
    if (touchEditor.draft) {
        handleTouchLayoutFinger(app, finger, controlPoint);
        return true;
    }
    SDL_FPoint point = raw;
    const bool inside = contains(app.gameArea, output);
    intoGameArea(app, point.x, point.y);
    const auto id = finger.fingerID;
    const bool down = event.type == SDL_EVENT_FINGER_DOWN;
    const bool cancelled = event.type == SDL_EVENT_FINGER_CANCELED;
    const bool release = event.type == SDL_EVENT_FINGER_UP || cancelled;

    if (handleMagnifierFinger(app, finger, point, inside)) return true;
    if (handleNpcMagnifierButton(app, finger, point, inside)) return true;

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

    if (handleMenuFinger(app, id, point, down, release, cancelled)) return true;
    if (down && touch.inventoryButtons && !contains(buttonBounds(app, invButton), controlPoint) &&
        !contains(buttonBounds(app, bagButton), controlPoint) && !contains(buttonBounds(app, bookButton), controlPoint)) {
        touch.inventoryButtons = false;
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
        onPlayfield = touch.tapMovement || !containsStick(controlPoint);
        for (int index = 0; onPlayfield && index < static_cast<int>(labels.size()); ++index) {
            if (buttonVisible(app, index)) onPlayfield = !contains(buttonBounds(app, index), controlPoint);
        }
    }

    if (touch.action == id) {
        touch.dragged |= distance(controlPoint, touch.actionStart) > touch.actionSize * 0.36f;
        const bool dragAim = touch.dragged && cameraEnabled(app) && locationSpell(app, touch.actionIndex);
        if (dragAim && onPlayfield && !release) touch.aimPoint = point;
        if (release) {
            touch.action.reset();
            if (dragAim) touch.aimPoint.reset();
            if (!cancelled && controlsVisible(app)) {
                const int index = touch.actionIndex;
                if (index == itemButton && touch.itemShortcut && !touch.itemHeld && !touch.dragged &&
                    SDL_GetTicks() - touch.actionStarted >= itemHoldMs) {
                    openItemMenu();
                }
                if (index < 6 || ((index < resetZoomButton || buttonVisible(app, index)) &&
                                  (!touch.itemHeld || index != itemButton) &&
                                  contains(buttonBounds(app, index), controlPoint))) {
                    runButton(app, index, controlPoint, point, inside, onPlayfield);
                }
            }
            if (touch.actionIndex == bagButton || touch.actionIndex == bookButton) touch.inventoryButtons = false;
        }
        return true;
    }
    if (touch.stick == id) {
        const auto box = touchBoxes[MoveStick];
        touch.stickVector = {controlPoint.x - box.x - box.w / 2, controlPoint.y - box.y - box.h / 2};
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
            contains(buttonBounds(app, itemButton), controlPoint)) {
            setItemShortcut(app, *touch.draggedItemType);
            app.inventory->cancelDrag();
            touch.pointer.reset();
            return true;
        }
        if (release && !cancelled && app.book && app.book->isOpen()) {
            if (const auto spell = app.book->dragging(); spell != 0) {
                for (int i = 0; i < 5; ++i) {
                    if (contains(buttonBounds(app, i), controlPoint)) {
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
    const bool cameraTap = onPlayfield && !app.armed && !touch.targetRelease;
    if (cameraFinger(app, finger, point, cameraTap) || targetFinger(app, finger, point, onPlayfield)) return true;
    if (!touch.pointer && app.tradeScreens && (inside || !down) &&
        app.tradeScreens->touchStock(finger, controlPoint, view.viewWidth, view.viewHeight)) {
        app.testMouse = raw;
        return true;
    }
    if (!down) return true;

    if (controlsVisible(app)) {
        if (!touch.tapMovement && !touch.stick && containsStick(controlPoint)) {
            touch.stick = id;
            touch.stickVector = {};
            touch.stickMoving = false;
            return true;
        }
        for (int i = 0; !touch.action && i < static_cast<int>(labels.size()); ++i) {
            if (!buttonVisible(app, i)) continue;
            const auto box = buttonBounds(app, i);
            if (contains(box, controlPoint)) {
                touch.action = id;
                touch.actionIndex = i;
                touch.actionStart = controlPoint;
                touch.actionSize = box.w;
                touch.actionStarted = SDL_GetTicks();
                touch.itemHeld = false;
                touch.dragged = false;
                return true;
            }
        }

    }
    if (inside && app.armed && controlsVisible(app) && cameraEnabled(app)) {
        // Native bar and panel touches put the spell down. Only the playfield can confirm it.
        cancelTouchTarget(app);
        return true;
    }
    if (inside && !touch.camera.consumed && !touch.pointer) {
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
        if (!touch.mouseAiming && !app.pads.padInUse()) cancelTouchTarget(app);
        return fallback;
    }
    if (castAimActive()) {
        setCombatCursor(app, touch.castAim->point, touch.castAim->sprite);
    } else {
        touch.castAim.reset();
    }
    if (!app.armed && touch.aimFinger) {
        touch.aimFinger.reset();
        touch.aimPoint.reset();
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
        if (std::hypot(way.x, way.y) < touchBoxes[MoveStick].w * (0.12f / 1.55f)) {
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
        const float reach = touch.stick ? pad::stickReach(length / (touchBoxes[MoveStick].w * 0.5f)) : length;
        client.setCursor(static_cast<int>(pos->first + touch.direction.x * reach),
                         static_cast<int>(pos->second + touch.direction.y * reach));
        client.setCursorSprite(std::nullopt);
    }
    client.move(pick::facing(0, 0, way.x, way.y, std::nullopt));
    return PadSteer::Moves;
}

enum class TouchLayer { InGame, Border, Editor };

inline void drawTouch(const App& app, TouchLayer layer = TouchLayer::InGame, const SDL_FRect* clip = nullptr)
{
    const bool editing = layer == TouchLayer::Editor;
    const bool border = layer == TouchLayer::Border;
    if (!editing && touchEditor.draft) return;
    if (layer == TouchLayer::InGame) updateTouchMenus(app);
    const bool gameplay = editing || controlsVisible(app);
    const bool npcInteraction = !editing && npcInteractionOpen(app) && magnifierAvailable(app);
    if ((!gameplay && !npcInteraction && !touch.resumeRequired) || !app.font) return;
    if (border && (!gameplay || touch.resumeRequired)) return;
    const auto drawBounds = [&](SDL_FRect box) {
        return layer == TouchLayer::InGame ? box : moveTouchBox(box, {app.gameArea.x, app.gameArea.y});
    };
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
    if (gameplay && (editing || !touch.tapMovement) && (!clip || touchBoxesOverlap(touchBoxes[MoveStick], *clip))) {
        art::stick(app.renderer, drawBounds(touchBoxes[MoveStick]), touch.stickVector, touch.stick.has_value());
    }
    const auto& self = app.live->client().world().self();
    const auto* bottles = quickbarState(app).bottles;
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        if (!editing && ((!gameplay && i != magnifyButton) || !buttonVisible(app, i))) continue;
        const auto local = npcInteraction ? inGameButtonBounds(app, menuButton) : buttonBounds(app, i);
        if (clip && !touchBoxesOverlap(*clip, local)) continue;
        const auto box = drawBounds(local);
        const auto slot = i < 5 ? app.bars.current()[static_cast<std::size_t>(i)].id : 0;
        const bool itemAssigned = i == itemButton && touch.itemShortcut != 0;
        const bool unavailable = (slot && isWarrior(app) && slot < self.abilityReady.size() && !self.abilityReady[slot]) ||
                                 (bottles && (i == 7 || i == 8) && bottles->count(i - 7) == 0);
        const bool bagOpen = app.inventory && app.inventory->isOpen();
        const bool bookOpen = app.book && app.book->isOpen();
        const bool selected = touch.pendingSlot == i ||
                              (i < 5 && app.armed && !app.armed->ability && !app.armed->trap &&
                               slot == app.armed->id && locationSpell(app, i)) ||
                              (i == invButton && (touch.inventoryButtons || bagOpen || bookOpen)) ||
                              (i == bagButton && bagOpen) || (i == bookButton && bookOpen) ||
                              (i == useButton && touch.menu == TouchMenu::Use) ||
                              (i == mapButton && app.minimap && app.minimap->shown());
        const bool pressed = (touch.action && touch.actionIndex == i) || (npcInteraction && touch.magnifier.npcButton);
        const auto state = pressed ? art::State::Pressed :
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
    if (editing) {
        if (touchEditor.cluster) {
            const auto box = drawBounds(touchBoxes[*touchEditor.cluster]);
            SDL_SetRenderDrawColor(app.renderer, 245, 209, 148, 255);
            SDL_RenderRect(app.renderer, &box);
        }
        for (int i = 0; i < static_cast<int>(touchLayoutCommands.size()); ++i) {
            const auto box = drawBounds(touchLayoutCommandBounds(app, i));
            art::tile(app.renderer, box, touchEditor.command == i ? art::State::Pressed : art::State::Ready);
            label(box, touchLayoutCommands[static_cast<std::size_t>(i)], 0.35f, 0.27f, false);
        }
        const auto center = touchLayoutCommandBounds(app, 1);
        const auto hint = drawBounds({touchSafeArea.x, center.y + center.h, touchSafeArea.w, center.h * 0.5f});
        label(hint, touchEditor.saveFailed ? "Could not save layout" : "Drag the control groups", 0.12f, 0.45f, false);
        return;
    }
    if (border) return;
    for (std::size_t row = 0; row < menuRows(); ++row) {
        const auto box = menuBounds(app, row);
        const auto state = touch.menuRow == static_cast<int>(row) && touch.menuFinger
                               ? art::State::Pressed : art::State::Ready;
        art::tile(app.renderer, box, state);
        const std::string_view title = touch.menu == TouchMenu::ClearItem ? "Clear shortcut" :
            row < menuChoices() ? std::string_view(touch.useOptions[touch.menuPage + row].label) : "More choices";
        const int pixels = std::max(12, static_cast<int>(box.h * 0.29f));
        const auto lines = app.font->wrap(title, pixels, box.w - box.h * 0.6f);
        const auto count = std::min<std::size_t>(2, lines.size());
        const float lineHeight = app.font->lineHeight(pixels);
        float y = box.y + (box.h - count * lineHeight) * 0.5f;
        for (std::size_t line = 0; line < count; ++line) {
            const float width = app.font->measure(lines[line], pixels);
            app.font->draw(lines[line], box.x + (box.w - width) * 0.5f, y, pixels, {252, 228, 183, 255});
            y += lineHeight;
        }
    }
}

inline void drawWindowTouch(const App& app)
{
    if (touchEditor.draft) {
        drawTouch(app, TouchLayer::Editor);
        return;
    }
    const SDL_FRect game{0, 0, app.gameArea.w, app.gameArea.h};
    if (!controlsVisible(app) || touch.resumeRequired || std::ranges::all_of(touchBoxes, [&](SDL_FRect box) {
            return touchBoxInside(box, game);
        })) return;

    // The game target already contains the in-game parts. Draw only the complementary regions.
    const auto& safe = touchSafeArea;
    const std::array<SDL_FRect, 4> borders{{
        {safe.x, safe.y, safe.w, -safe.y},
        {safe.x, game.h, safe.w, safe.y + safe.h - game.h},
        {safe.x, 0, -safe.x, game.h},
        {game.w, 0, safe.x + safe.w - game.w, game.h},
    }};
    const bool hadClip = SDL_RenderClipEnabled(app.renderer);
    SDL_Rect previous{};
    if (hadClip) SDL_GetRenderClipRect(app.renderer, &previous);
    for (const auto& border : borders) {
        if (border.w <= 0 || border.h <= 0) continue;
        SDL_Rect clip{static_cast<int>(app.gameArea.x + border.x), static_cast<int>(app.gameArea.y + border.y),
                      static_cast<int>(border.w), static_cast<int>(border.h)};
        if (hadClip) {
            SDL_Rect intersection{};
            if (!SDL_GetRectIntersection(&clip, &previous, &intersection)) continue;
            clip = intersection;
        }
        SDL_SetRenderClipRect(app.renderer, &clip);
        drawTouch(app, TouchLayer::Border, &border);
    }
    SDL_SetRenderClipRect(app.renderer, hadClip ? &previous : nullptr);
}

inline void destroyMagnifierTexture()
{
    auto& crop = touch.magnifier.crop;
    if (crop) SDL_DestroyTexture(std::exchange(crop, nullptr));
}

inline bool captureMagnifier(const App& app, const SDL_FRect& source, int width, int height)
{
    auto& magnifier = touch.magnifier;
    auto* scene = SDL_GetRenderTarget(app.renderer);
    if (!scene || scene != app.gammaTarget || width <= 0 || height <= 0) return false;

    float currentWidth = 0, currentHeight = 0;
    if (magnifier.crop &&
        (!SDL_GetTextureSize(magnifier.crop, &currentWidth, &currentHeight) ||
         currentWidth != width || currentHeight != height)) {
        destroyMagnifierTexture();
    }
    if (!magnifier.crop) {
        magnifier.crop = SDL_CreateTexture(app.renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                                           width, height);
        if (!magnifier.crop) return false;
        SDL_SetTextureBlendMode(magnifier.crop, SDL_BLENDMODE_NONE);
    }
    SDL_ScaleMode scaleMode;
    if (!SDL_GetTextureScaleMode(scene, &scaleMode)) return false;
    if (!SDL_SetRenderTarget(app.renderer, magnifier.crop)) return false;
    const bool copied = SDL_SetTextureScaleMode(scene, SDL_SCALEMODE_NEAREST) &&
                        SDL_RenderTexture(app.renderer, scene, &source, nullptr);
    SDL_SetTextureScaleMode(scene, scaleMode);
    return SDL_SetRenderTarget(app.renderer, scene) && copied;
}

inline void drawMagnifiedTouch(const App& app)
{
    if (!magnifierActive(app)) {
        drawTouch(app);
        return;
    }
    auto& magnifier = touch.magnifier;
    const auto box = magnifierBounds(app);
    const float border = std::max(2.0f, std::round(buttonSize(app) * 0.04f));
    constexpr int grid = static_cast<int>(Magnifier::defaultZoom);
    const int width = grid * static_cast<int>((box.w - 2 * border) / grid);
    const int height = grid * static_cast<int>((box.h - 2 * border) / grid);
    const float viewWidth = app.camera.viewWidth;
    const float viewHeight = app.camera.viewHeight;
    const float sourceWidth = width / magnifier.zoom;
    const float sourceHeight = height / magnifier.zoom;
    const SDL_FRect source{
        std::clamp(std::round(magnifier.point->x * viewWidth - sourceWidth * 0.5f), 0.0f, viewWidth - sourceWidth),
        std::clamp(std::round(magnifier.point->y * viewHeight - sourceHeight * 0.5f), 0.0f, viewHeight - sourceHeight),
        sourceWidth, sourceHeight,
    };
    // Take the crop before drawing the in-game controls.
    const bool captured = captureMagnifier(app, source, width, height);
    if (!captured) magnifier.close();
    drawTouch(app);
    if (!captured) return;

    SDL_SetRenderDrawBlendMode(app.renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(app.renderer, 28, 21, 15, 255);
    const auto outside = art::inset(source, -1.0f);
    const auto inside = art::inset(source, 1.0f);
    SDL_RenderRect(app.renderer, &outside);
    SDL_RenderRect(app.renderer, &inside);
    SDL_SetRenderDrawColor(app.renderer, 252, 214, 148, 255);
    SDL_RenderRect(app.renderer, &source);
    SDL_SetRenderDrawColor(app.renderer, 28, 21, 15, 255);
    SDL_RenderFillRect(app.renderer, &box);
    SDL_SetRenderDrawColor(app.renderer, 252, 214, 148, 255);
    SDL_RenderRect(app.renderer, &box);
    const SDL_FRect preview{
        box.x + std::floor((box.w - width) * 0.5f),
        box.y + std::floor((box.h - height) * 0.5f),
        static_cast<float>(width), static_cast<float>(height),
    };
    SDL_RenderTexture(app.renderer, magnifier.crop, nullptr, &preview);
}

} // namespace noxsdl::android
