"""Apply the Android entry point and platform hooks to the pinned source."""
import hashlib
from pathlib import Path
import shutil
import sys


def replace(root, relative, original, replacement):
    path = root / relative
    content = path.read_text()
    if content.count(original) != 1:
        raise SystemExit(f"{relative}: expected exactly one upstream match")
    path.write_text(content.replace(original, replacement, 1))


def prepare(source, destination):
    overlay = Path(__file__).resolve().parent
    platform_sources = sorted([*overlay.glob("*.hpp"), *overlay.glob("*.cpp")])
    digest = hashlib.sha256()
    for root, paths in ((source, sorted(source.rglob("*"))), (overlay, [Path(__file__), *platform_sources])):
        for path in paths:
            if not path.is_file():
                continue
            digest.update(path.relative_to(root).as_posix().encode())
            digest.update(b"\0")
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    stamp = digest.hexdigest()
    marker = destination / ".android-overlay"
    if marker.is_file() and marker.read_text() == stamp:
        return

    staging = destination.with_suffix(".staging")
    if staging.exists():
        shutil.rmtree(staging)
    shutil.copytree(source, staging)
    replace(staging, "cmake/NoxDependencies.cmake",
            '    set(SDL_SHARED OFF CACHE BOOL "" FORCE)\n    set(SDL_STATIC ON CACHE BOOL "" FORCE)',
            '''    if(ANDROID)
        set(SDL_SHARED ON CACHE BOOL "" FORCE)
        set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
    endif()''')
    replace(staging, "noxsdl/CMakeLists.txt", "add_executable(noxsdl WIN32\n", "set(NOXSDL_SOURCES\n")
    replace(staging, "noxsdl/CMakeLists.txt", "    src/weather.cpp\n)\n",
            """    src/weather.cpp
)
if(ANDROID)
    add_library(noxsdl SHARED ${NOXSDL_SOURCES} src/android_save_info.cpp)
else()
    add_executable(noxsdl WIN32 ${NOXSDL_SOURCES})
endif()
""")
    replace(staging, "noxsdl/src/backend_hooks.hpp", "#else\ninline const std::filesystem::path& settingsDirectory",
            """#elif defined(SDL_PLATFORM_ANDROID)
inline const std::filesystem::path& settingsDirectory(const std::filesystem::path&) {
    static const auto path = std::filesystem::path(SDL_GetAndroidInternalStoragePath()) / "user";
    return path;
}
inline SDL_WindowFlags additionalWindowFlags() { return SDL_WINDOW_FULLSCREEN; }
inline std::optional<SDL_Rect> usableRenderArea(SDL_Renderer* renderer) {
    SDL_Rect bounds;
    if (SDL_GetRenderSafeArea(renderer, &bounds)) return bounds;
    return std::nullopt;
}
#else
inline const std::filesystem::path& settingsDirectory""")
    for path in platform_sources:
        shutil.copy2(path, staging / "noxsdl/src" / path.name)
    replace(staging, "noxsdl/src/main.cpp", '#include "backend_hooks.hpp"',
            '#include "backend_hooks.hpp"\n#if defined(SDL_PLATFORM_ANDROID)\n#include "android_start.hpp"\n#include "android_touch.hpp"\n#endif')
    replace(staging, "noxsdl/src/main.cpp", "    startLog(argc, argv);",
            """#if defined(SDL_PLATFORM_ANDROID)
    if (!noxsdl::android::prepareProcess()) return SDL_APP_FAILURE;
    noxsdl::android::loadTouchSettings();
#endif
    startLog(argc, argv);""")
    for file in ("menus.cpp", "cinematics.cpp"):
        relative = f"noxsdl/src/{file}"
        header = f'#include "{file.removesuffix(".cpp")}.hpp"'
        replace(staging, relative, header,
                header + '\n#if defined(SDL_PLATFORM_ANDROID)\n#include "android_save_rows.hpp"\n#endif')
    replace(staging, "noxsdl/src/menus.cpp",
            "    if (const int newest = saves::latest(soloSlots_); newest != -1) {",
            """#if defined(SDL_PLATFORM_ANDROID)
    android::setupSaveRows(*lists, *dates, *names);
#endif
    if (const int newest = saves::latest(soloSlots_); newest != -1) {""")
    replace(staging, "noxsdl/src/cinematics.cpp",
            "    const LoadMenuButtons buttons = loadMenuButtons(saved);",
            """#if defined(SDL_PLATFORM_ANDROID)
    android::setupSaveRows(*lists, *dates, *names);
#endif
    const LoadMenuButtons buttons = loadMenuButtons(saved);""")
    replace(staging, "noxsdl/src/options_window.cpp",
            "    window_ = gui_.load(optionsDef, proc);",
            """#if defined(SDL_PLATFORM_ANDROID)
    if (inGame) {
        // Use the original close action with a larger, labelled touch target under the panels.
        if (auto back = std::ranges::find(optionsDef.children, kClose, &nox::gui::WindowDef::id);
            back != optionsDef.children.end()) {
            optionsDef.height = 480;
            back->x = 248;
            back->y = 432;
            back->width = 144;
            back->height = 38;
            back->status &= ~(st::Hidden | st::Image);
            back->text = "OptsBack.wnd:Back";
            back->enabledColor = {161, 124, 78};
            back->hiliteColor = {240, 180, 42};
            back->backgroundColor = {41, 31, 21};
            back->selectedColor = {86, 63, 37};
        }
    }
#endif
    window_ = gui_.load(optionsDef, proc);""")
    replace(staging, "noxsdl/src/quit_menu.cpp",
            "    case kOptions:\n        return closeThen(&Callbacks::options);",
            """    case kOptions:
#if defined(SDL_PLATFORM_ANDROID)
        if (solo_ && callbacks_.options) {
            // Keep the play session paused while Options and its subpages own the UI.
            deferred_.push_back([this] { callbacks_.options(); });
            return true;
        }
#endif
        return closeThen(&Callbacks::options);""")
    replace(staging, "noxsdl/src/main.cpp",
            "    if (app->live && app->quitMenu) {\n        app->quitMenu->draw",
            """    if (app->live && app->quitMenu
#if defined(SDL_PLATFORM_ANDROID)
        && !(app->options && app->options->isOpen())
        && !(app->inputConfig && app->inputConfig->isOpen())
        && !(app->controllerWindow && app->controllerWindow->isOpen())
#endif
    ) {
        app->quitMenu->draw""")
    replace(staging, "noxsdl/src/minimap.cpp",
            "    const float gameH = static_cast<float>(h) / scale;",
            """#if !defined(SDL_PLATFORM_ANDROID)
    const float gameH = static_cast<float>(h) / scale;
#endif""")
    replace(staging, "noxsdl/src/minimap.cpp",
            "    const float top = std::floor((gameH - size) / 2);",
            """#if defined(SDL_PLATFORM_ANDROID)
    // Leave the lower-left playfield free for the touch thumbstick.
    const float top = 8.0f;
#else
    const float top = std::floor((gameH - size) / 2);
#endif""")
    replace(staging, "noxsdl/src/audio.hpp", "    /// Once a frame.\n    void update();",
            """#if defined(SDL_PLATFORM_ANDROID)
    void setActivityAudioPaused(bool paused) {
        if (!stream_) return;
        if (paused) SDL_PauseAudioStreamDevice(stream_);
        else SDL_ResumeAudioStreamDevice(stream_);
    }
#endif
    /// Once a frame.
    void update();""")
    replace(staging, "noxsdl/src/main.cpp", "    LocalHost::pumpRetired();",
            """#if defined(SDL_PLATFORM_ANDROID)
    if (noxsdl::android::touch.background) {
        // The solo save needs its client to service the host's save-serialization callback.
        // Keep that exchange alive without drawing to Android's suspended surface.
        if (app->host && app->live) {
            app->host->beginFrame();
            app->live->update();
        }
        SDL_Delay(16);
        return SDL_APP_CONTINUE;
    }
#endif
    LocalHost::pumpRetired();""")
    for old in (
        "            SDL_StartTextInput(app->window); // for the menus' entry fields",
        "            SDL_StartTextInput(app.window);",
    ):
        replace(staging, "noxsdl/src/main.cpp", "\n" + old + "\n",
                "\n#if !defined(SDL_PLATFORM_ANDROID)\n" + old + "\n#endif\n")
    replace(staging, "noxsdl/src/gui.cpp",
            "            setFocus(h); // an entry field takes the focus when clicked\n        }",
            """            setFocus(h); // an entry field takes the focus when clicked
#if defined(SDL_PLATFORM_ANDROID)
            if (auto* window = SDL_GetWindowFromID(event.button.windowID)) SDL_StartTextInput(window);
#endif
        }
#if defined(SDL_PLATFORM_ANDROID)
        else if (auto* window = SDL_GetWindowFromID(event.button.windowID); window && SDL_TextInputActive(window)) {
            SDL_StopTextInput(window);
        }
#endif""")
    for following in ("        return SDL_APP_CONTINUE;\n    }\n    const bool failed",
                      "        return SDL_APP_CONTINUE;\n    }\n    return failed"):
        old = "        SDL_StartTextInput(app.window);\n" + following
        replace(staging, "noxsdl/src/main.cpp", old,
                "#if !defined(SDL_PLATFORM_ANDROID)\n        SDL_StartTextInput(app.window);\n#endif\n" + following)
    replace(staging, "noxsdl/src/main.cpp", "    if (!SDL_Init(SDL_INIT_VIDEO)) {",
            """#if defined(SDL_PLATFORM_ANDROID)
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) {""")
    replace(staging, "noxsdl/src/main.cpp",
            "    // ((noxcpp) Escape, or the pad's B or Start, skips the update check's wait:",
            """#if defined(SDL_PLATFORM_ANDROID)
    if (noxsdl::android::handleTouch(*app, *event)) return SDL_APP_CONTINUE;
#endif
    // ((noxcpp) Escape, or the pad's B or Start, skips the update check's wait:""")
    replace(staging, "noxsdl/src/main.cpp",
            "        app.camera.zoom = viewZoom(app); // a game's view is fixed by its Options",
            """        app.camera.zoom = viewZoom(app);
#if defined(SDL_PLATFORM_ANDROID)
        noxsdl::android::syncCamera(app);
        if (noxsdl::android::cameraEnabled(app) && !app.joinWaiting) app.camera.zoom *= noxsdl::android::touch.camera.zoom;
#endif""")
    replace(staging, "noxsdl/src/main.cpp", "    layoutView(*app, embedded);",
            """#if defined(SDL_PLATFORM_ANDROID)
    noxsdl::android::interfaceZoom = noxsdl::android::cameraEnabled(*app) && !app->joinWaiting
        ? noxsdl::android::touch.camera.zoom : 1.0f;
#endif
    layoutView(*app, embedded);""")
    replace(staging, "noxsdl/src/main.cpp",
            "            app->camera.x = std::round(pos->x * app->camera.zoom) / app->camera.zoom;\n"
            "            app->camera.y = std::round(pos->y * app->camera.zoom) / app->camera.zoom;",
            """#if defined(SDL_PLATFORM_ANDROID)
            noxsdl::android::followCamera(*app, *pos);
#else
            app->camera.x = std::round(pos->x * app->camera.zoom) / app->camera.zoom;
            app->camera.y = std::round(pos->y * app->camera.zoom) / app->camera.zoom;
#endif""")
    replace(staging, "noxsdl/src/main.cpp",
            "    if (app.lighting) {\n            const auto frame =",
            """#if defined(SDL_PLATFORM_ANDROID)
    const Camera sightView = noxsdl::android::sightCamera(app);
#else
    const Camera& sightView = app.camera;
#endif
    if (app.lighting) {
            const auto frame =""")
    replace(staging, "noxsdl/src/main.cpp", "app.view->ambientAt(app.camera.x, app.camera.y)",
            "app.view->ambientAt(sightView.x, sightView.y)")
    replace(staging, "noxsdl/src/main.cpp", "SightMap::blockerArea(app.camera)", "SightMap::blockerArea(sightView)")
    replace(staging, "noxsdl/src/main.cpp", "app.sight.build(app.camera, app.view->walls()",
            "app.sight.build(sightView, app.view->walls()")
    replace(staging, "noxsdl/src/main.cpp",
            "    updatePending(app); // (a map editor",
            """#if defined(SDL_PLATFORM_ANDROID)
    noxsdl::android::resolveUse(app, sight, liveCodes);
#endif
    updatePending(app); // (a map editor""")
    replace(staging, "noxsdl/src/main.cpp", "            extra = liveSprites(*app, markers, healthBars);",
            """            extra = liveSprites(*app, markers, healthBars);
#if defined(SDL_PLATFORM_ANDROID)
            noxsdl::android::resolveWorldTap(*app);
#endif""")
    replace(staging, "noxsdl/src/live_scene.cpp", '#include "app.hpp"',
            """#include "app.hpp"
#if defined(SDL_PLATFORM_ANDROID)
#include "android_touch.hpp"
#endif""")
    replace(staging, "noxsdl/src/live_scene.cpp",
            "    const float cursorX = app.camera.left() + mouse.x / app.camera.zoom;\n"
            "    const float cursorY = app.camera.top() + mouse.y / app.camera.zoom;",
            """    SDL_FPoint cursor{app.camera.left() + mouse.x / app.camera.zoom,
                      app.camera.top() + mouse.y / app.camera.zoom};
#if defined(SDL_PLATFORM_ANDROID)
    if (android::touch.worldTap) cursor = *android::touch.worldTap;
#endif
    const float cursorX = cursor.x;
    const float cursorY = cursor.y;""")
    replace(staging, "noxsdl/src/live_scene.cpp",
            "    const bool seeInvisible = seesInvisible(client);",
            """    const bool seeInvisible = seesInvisible(client);
#if defined(SDL_PLATFORM_ANDROID)
    android::touch.nearbyDrawables.clear();
    const auto useFrom = android::checkingUse() ? client.position() : std::nullopt;
#endif""")
    replace(staging, "noxsdl/src/live_scene.cpp",
            "        // (noxcpp) The game controller's aim and A: the creatures and the things near us in sight.",
            """#if defined(SDL_PLATFORM_ANDROID)
        // Keep the same hoverable drawables as the native interaction. Touch checks sight
        // once this frame's player-centered polygon is available.
        if (useFrom && pad::distance({static_cast<float>(useFrom->first), static_cast<float>(useFrom->second)},
                                     {p.x, p.y}) <= 130.0f && hoverable(netCode, d, *a)) {
            android::touch.nearbyDrawables.push_back(netCode);
        }
#endif
        // (noxcpp) The game controller's aim and A: the creatures and the things near us in sight.""")
    replace(staging, "noxsdl/src/main.cpp", "    const PadSteer steer = padSteer(app);",
            """    auto steer = padSteer(app);
#if defined(SDL_PLATFORM_ANDROID)
    steer = noxsdl::android::steerTouch(app, steer);
    const bool touchAttack = std::exchange(noxsdl::android::touch.attack, false);
    const bool touchCombatAim = std::exchange(noxsdl::android::touch.combatAim, false);
#else
    constexpr bool touchAttack = false;
    constexpr bool touchCombatAim = false;
#endif""")
    replace(staging, "noxsdl/src/main.cpp",
            "    const bool mouseAims = !app.pads.padInUse() || app.view3d.active();",
            """#if defined(SDL_PLATFORM_ANDROID)
    const bool mouseAims = app.view3d.active() ||
        (!touchCombatAim && !app.pads.padInUse() && noxsdl::android::touch.mouseAiming);
#else
    const bool mouseAims = !app.pads.padInUse() || app.view3d.active();
#endif""")
    replace(staging, "noxsdl/src/main.cpp", "    client.holdAction(keysFree && app.input && app.input->held(kAction));",
            "    client.holdAction(keysFree && (touchAttack || (app.input && app.input->held(kAction))));")
    replace(staging, "noxsdl/src/main.cpp", "    if (steer == PadSteer::None && mouseAims) { // (the pad's cursor point is padSteer's)",
            "    if (steer == PadSteer::None && mouseAims && !touchCombatAim) { // (the pad's cursor point is padSteer's)")
    replace(staging, "noxsdl/src/main.cpp", "        drawGameHud(*app);",
            """        drawGameHud(*app);
#if defined(SDL_PLATFORM_ANDROID)
        noxsdl::android::drawTouch(*app);
#endif""")
    replace(staging, "noxsdl/src/main.cpp", '            SDL_Log("noxsdl %s: menus", nox::version());',
            """#if defined(SDL_PLATFORM_ANDROID)
            std::ofstream(app->gameDir / ".opened").put('1');
#endif
            SDL_Log("noxsdl %s: menus", nox::version());""")
    replace(staging, "noxcore/src/server/game_host.cpp", '#include "noxcore/server/game_host.hpp"',
            '#include "noxcore/server/game_host.hpp"\n#if defined(__ANDROID__)\n#include <fstream>\n#endif')
    replace(staging, "noxcore/src/server/game_host.cpp",
            "            return saveSoloGame(server_, {.gameDir = options_.saveDir, .clientSections = options_.clientSections}, name, exit);",
            """            const bool saved = saveSoloGame(server_, {.gameDir = options_.saveDir, .clientSections = options_.clientSections}, name, exit);
#if defined(__ANDROID__)
            if (saved && (name == "RECOVERY_A" || name == "RECOVERY_B")) {
                const auto temporary = options_.saveDir / ".recovery-next";
                std::ofstream output(temporary);
                output << name;
                output.close();
                if (output) {
                    std::error_code error;
                    std::filesystem::rename(temporary, options_.saveDir / "recovery", error);
                }
            }
#endif
            return saved;""")
    replace(staging, "noxsdl/src/inventory.hpp", "    std::optional<Drag> drag_;",
            """    std::optional<Drag> drag_;
#if defined(SDL_PLATFORM_ANDROID)
    std::optional<std::uint16_t> touchItem_;
    std::uint32_t touchItemAt_ = 0;
#endif""")
    replace(staging, "noxsdl/src/inventory.cpp",
            "    if (!contains(x, y, w, h)) {\n        end = DragEnd::Outside;",
            """#if defined(SDL_PLATFORM_ANDROID)
    if (!contains(x, y, w, h)) {
        putBack(d, d.pad);
        return true;
    }
    if (dx * dx + dy * dy < 100) {
        if (nowMs - d.atMs >= 550 && askAmount_ && actions.drop) {
            putBack(d, d.pad);
            const auto& item = inv.at(d.netCode);
            const auto drop = actions.drop;
            const SDL_Point ground = toWorld(w * 0.5f, h * 0.5f);
            askAmount_(text("guiinv.c:DropLabel"), item.typeId, item.modifiers, 1, {x, y},
                       [drop, id = d.netCode, ground](int count) {
                           if (count > 0) drop(id, ground.x, ground.y);
                       });
            touchItem_.reset();
            return true;
        }
        if (nowMs - d.atMs < 333 && (touchItem_ != d.netCode || nowMs - touchItemAt_ > 450)) {
            touchItem_ = d.netCode;
            touchItemAt_ = nowMs;
            putBack(d, d.pad);
            return true;
        }
    }
    touchItem_.reset();
#endif
    if (!contains(x, y, w, h)) {
        end = DragEnd::Outside;""")
    replace(staging, "noxsdl/src/spellbook.hpp", "    void hide(bool reset = false);",
            """    void hide(bool reset = false);
#if defined(SDL_PLATFORM_ANDROID)
    void swipe(bool forward, const BookContext& ctx) {
        turn(forward ? Anim::Forward : Anim::Backward, ctx);
    }
#endif""")
    replace(staging, "noxsdl/src/trade_screens.cpp",
            "} // namespace\n\nTradeScreens::TradeScreens",
            """float tradeScale(int width, int height, bool expanded)
{
    const float base = Hud::scale(width, height);
#if defined(SDL_PLATFORM_ANDROID)
    if (expanded) {
        const float fit = static_cast<float>(width) / 680.0f;
        const float unzoomed = android::baseHudScale(width, height);
        const float preferred = std::max(unzoomed, std::min({fit, height / 390.0f, unzoomed * 1.5f}));
        return android::fittedZoom(preferred, std::min(fit, height / 390.0f), android::interfaceZoom);
    }
#else
    (void)expanded;
#endif
    return base;
}

} // namespace

TradeScreens::TradeScreens""")
    replace(staging, "noxsdl/src/trade_screens.cpp",
            "    gui_.setPlacement([](int w, int h) {\n        const float s = Hud::scale(w, h);",
            "    gui_.setPlacement([this](int w, int h) {\n        const float s = tradeScale(w, h, shop_.open || dialog_.open);")
    replace(staging, "noxsdl/src/trade_screens.cpp",
            "    const float s = Hud::scale(w, h);\n    gameW_ =",
            "    const float s = tradeScale(w, h, world.trade().kind == nox::client::TradeState::Kind::Shop || world.dialog().open);\n    gameW_ =")
    replace(staging, "noxsdl/src/trade_screens.hpp",
            "    bool shopOpen() const { return shop_.open; }",
            """#if defined(SDL_PLATFORM_ANDROID)
    bool touchStock(const SDL_TouchFingerEvent& finger, SDL_FPoint point, int w, int h);
    void cancelStockTouch() { stockTouch_.reset(); }
    bool touchModalOpen() const { return amount_ || messageBox_; }
#endif
    bool shopOpen() const { return shop_.open; }""")
    replace(staging, "noxsdl/src/trade_screens.hpp",
            "    } shop_;\n",
            """    } shop_;
#if defined(SDL_PLATFORM_ANDROID)
    struct StockTouch {
        SDL_FingerID finger;
        SDL_FPoint start;
        int scroll;
        std::optional<int> slot;
        bool dragged = false;
    };
    std::optional<StockTouch> stockTouch_;
#endif
""")
    replace(staging, "noxsdl/src/trade_screens.cpp", "constexpr int kStockScrollMax = 300;",
            """#if defined(SDL_PLATFORM_ANDROID)
constexpr int kStockScrollMax = 8 * kCell; // ten rows, two visible
#else
constexpr int kStockScrollMax = 300;
#endif""")
    replace(staging, "noxsdl/src/trade_screens.cpp",
            '            slider->enabledImage = "ShopInventorySlider";',
            """#if defined(SDL_PLATFORM_ANDROID)
            if (auto* data = std::get_if<nox::gui::SliderData>(&slider->data)) data->max = kStockScrollMax;
#endif
            slider->enabledImage = "ShopInventorySlider";""")
    replace(staging, "noxsdl/src/trade_screens.cpp", "    shop_.mode = mode;",
            """#if defined(SDL_PLATFORM_ANDROID)
    cancelStockTouch();
#endif
    shop_.mode = mode;""")
    replace(staging, "noxsdl/src/trade_screens.cpp",
            "bool TradeScreens::pressStock(int slot, SDL_FPoint l)",
            """#if defined(SDL_PLATFORM_ANDROID)
bool TradeScreens::touchStock(const SDL_TouchFingerEvent& finger, SDL_FPoint point, int w, int h)
{
    const SDL_FPoint at = gui_.layoutPoint(point.x, point.y, w, h);
    if (!stockTouch_) {
        if (finger.type != SDL_EVENT_FINGER_DOWN || !shop_.open || shop_.mode != 2 || amount_ || messageBox_) {
            return false;
        }
        if (!inRect(at, rectOf(shop_.window ? shop_.window->find(kShopArea) : nullptr))) return false;
        stockTouch_ = StockTouch{finger.fingerID, at, shop_.scroll, stockAt(at)};
        return true;
    }
    if (finger.fingerID != stockTouch_->finger) return true;
    if (finger.type == SDL_EVENT_FINGER_CANCELED || amount_ || messageBox_) {
        cancelStockTouch();
        return true;
    }

    const float dy = at.y - stockTouch_->start.y;
    if (std::hypot(at.x - stockTouch_->start.x, dy) >= 10.0f) stockTouch_->dragged = true;
    if (stockTouch_->dragged) scrollStock(stockTouch_->scroll - static_cast<int>(std::lround(dy)));
    if (finger.type == SDL_EVENT_FINGER_UP) {
        const auto slot = stockTouch_->dragged ? std::nullopt : stockTouch_->slot;
        cancelStockTouch();
        if (slot && stockAt(at) == slot) pressStock(*slot, at);
    }
    return true;
}
#endif

bool TradeScreens::pressStock(int slot, SDL_FPoint l)""")
    for file, header in (
        ("hud.cpp", "hud.hpp"),
        ("gui.cpp", "gui.hpp"),
        ("trade_screens.cpp", "trade_screens.hpp"),
        ("spellbook.cpp", "spellbook.hpp"),
        ("overlays.cpp", "app.hpp"),
        ("centred_messages.cpp", "centred_messages.hpp"),
    ):
        include = f'#include "{header}"'
        replace(staging, f"noxsdl/src/{file}", include,
                include + '\n#if defined(SDL_PLATFORM_ANDROID)\n#include "android_ui_zoom.hpp"\n#endif')
    replace(staging, "noxsdl/src/spellbook.cpp", "    return {5, raised_ ? std::floor(H / 3) : H - 0x143};",
            """    const float original = raised_ ? std::floor(H / 3) : H - 0x143;
#if defined(SDL_PLATFORM_ANDROID)
    if (android::interfaceZoom > 1.0f) {
        // Keep the page above the fixed movement stick as it grows.
        return {5, std::clamp(original, 0.0f, std::max(0.0f, H * 0.44f - kHeight))};
    }
#endif
    return {5, original};""")
    replace(staging, "noxsdl/src/spellbook.cpp", "    pressed_ = index;\n    pressAt_ = {x / s, y / s};",
            """#if defined(SDL_PLATFORM_ANDROID)
    grab_.reset(); // This finger owns the spell, not the panel.
#endif
    pressed_ = index;
    pressAt_ = {x / s, y / s};""")
    replace(staging, "noxsdl/src/hud.cpp",
            "    return a11y::interfaceScale(base, w, h, a11y::current().interfaceSize);",
            """#if defined(SDL_PLATFORM_ANDROID)
    return android::nativeHudScale(w, h);
#else
    return a11y::interfaceScale(base, w, h, a11y::current().interfaceSize);
#endif""")
    replace(staging, "noxsdl/src/hud.cpp", "    const float base = std::max(1.0f, std::min(static_cast<float>(w) / 800.0f, static_cast<float>(h) / 600.0f));\n#if defined(SDL_PLATFORM_ANDROID)\n    return android::nativeHudScale(w, h);\n#else",
            """#if defined(SDL_PLATFORM_ANDROID)
    return android::nativeHudScale(w, h);
#else
    const float base = std::max(1.0f, std::min(static_cast<float>(w) / 800.0f, static_cast<float>(h) / 600.0f));""")
    replace(staging, "noxsdl/src/gui.cpp", "    return Painter(renderer, res_, width, height);",
            """#if defined(SDL_PLATFORM_ANDROID)
    if (android::interfaceZoom != 1.0f) {
        const float base = std::min(width / 640.0f, height / 480.0f);
        int halfWidth = 1, halfHeight = 1;
        for (const auto& window : tops_) {
            if (window->hidden()) continue;
            const auto pos = window->screenPos();
            halfWidth = std::max({halfWidth, 320 - pos.x, pos.x + window->rect.w - 320});
            halfHeight = std::max({halfHeight, 240 - pos.y, pos.y + window->rect.h - 240});
        }
        const float fit = std::min(width / (2.0f * halfWidth), height / (2.0f * halfHeight));
        const float scale = android::fittedZoom(base, fit, android::interfaceZoom);
        return Painter(renderer, res_, scale, std::floor((width - 640 * scale) / 2),
                       std::floor((height - 480 * scale) / 2));
    }
#endif
    return Painter(renderer, res_, width, height);""")
    replace(staging, "noxsdl/src/main.cpp",
            "        app.centred.draw(app.renderer, app.font.get(), w, gameWindowBox(app), Hud::scale(w, h) * a11y::textScale(),",
            """#if defined(SDL_PLATFORM_ANDROID)
        const float textScale = noxsdl::android::screenTextScale(w, h);
        const bool mobileMessages = noxsdl::android::interfaceZoom > 1.0f && noxsdl::android::controlsVisible(app);
        noxsdl::android::messageCeiling = mobileMessages ? noxsdl::android::buttonBounds(app, 0).y : 0.0f;
        const float room = mobileMessages ? 2.0f * std::min(noxsdl::android::buttonBounds(app, 9).x,
            noxsdl::android::buttonBounds(app, noxsdl::android::mapButton).x) - w - 16 : 0.0f;
        noxsdl::android::messageWidth = mobileMessages ? std::max(1.0f, room) : 0.0f;
#else
        const float textScale = Hud::scale(w, h) * a11y::textScale();
#endif
        app.centred.draw(app.renderer, app.font.get(), w, gameWindowBox(app), textScale,""")
    replace(staging, "noxsdl/src/centred_messages.cpp",
            "        float w = font->measure(s.text, size);",
            """#if defined(SDL_PLATFORM_ANDROID)
        float maxWidth = std::max(1.0f, std::min(view.w, static_cast<float>(screenWidth)) * 0.8f);
        if (android::messageWidth > 0.0f) maxWidth = std::min(maxWidth, android::messageWidth);
        const auto lines = font->wrap(s.text, size, maxWidth);
        if (android::messageCeiling > 0.0f) {
            y = std::min(y, android::messageCeiling - lineHeight - std::round(6 * scale));
        }
        y -= lineHeight * static_cast<float>(lines.empty() ? 0 : lines.size() - 1);
        y = std::max(y, view.y);
        const float bottom = std::min(view.y + view.h, y + lineHeight * static_cast<float>(lines.size()));
        float lineY = y;
        for (const auto& line : lines) {
            if (lineY + lineHeight > bottom + 0.5f) break;
            const float x = std::max(0.0f, (screenWidth - font->measure(line, size)) * 0.5f);
            for (const float dx : {-shadow, shadow}) {
                for (const float dy : {-shadow, shadow}) {
                    font->draw(line, x + dx, lineY + dy, size, {0, 0, 0, 255});
                }
            }
            font->draw(line, x, lineY, size, slotColour(s, n == 0));
            lineY += lineHeight;
        }
#else
        float w = font->measure(s.text, size);""")
    replace(staging, "noxsdl/src/centred_messages.cpp",
            "        y -= lineHeight + std::round(4 * scale);",
            "#endif\n        y -= lineHeight + std::round(4 * scale);")
    replace(staging, "noxsdl/src/overlays.cpp",
            "    const float t = s * a11y::textScale();\n    const int size = app.font->lineSize(10, t);",
            """#if defined(SDL_PLATFORM_ANDROID)
    const float t = android::screenTextScale(w, h);
#else
    const float t = s * a11y::textScale();
#endif
    const int size = app.font->lineSize(10, t);""")
    replace(staging, "noxsdl/src/overlays.cpp",
            "    const float s = base * a11y::textScale();",
            """#if defined(SDL_PLATFORM_ANDROID)
    const float s = android::interfaceZoom != 1.0f
        ? android::screenTextScale(app.camera.viewWidth, app.camera.viewHeight) : base * a11y::textScale();
#else
    const float s = base * a11y::textScale();
#endif""")
    replace(staging, "noxsdl/src/overlays.cpp",
            "        lines.push_back(app.tooltip.substr(from, nl == std::string::npos ? std::string::npos : nl - from));",
            """        const auto line = app.tooltip.substr(from, nl == std::string::npos ? std::string::npos : nl - from);
#if defined(SDL_PLATFORM_ANDROID)
        const auto wrapped = app.font->wrap(line, size, app.camera.viewWidth * 0.8f);
        if (wrapped.empty()) lines.emplace_back();
        else lines.insert(lines.end(), wrapped.begin(), wrapped.end());
#else
        lines.push_back(line);
#endif""")
    (staging / ".android-overlay").write_text(stamp)
    if destination.exists():
        # Retain timestamps of identical generated inputs for incremental native builds.
        for path in staging.rglob("*"):
            if not path.is_file():
                continue
            original = destination / path.relative_to(staging)
            if not original.is_file():
                continue
            if path.stat().st_mtime_ns != original.stat().st_mtime_ns and path.read_bytes() == original.read_bytes():
                shutil.copystat(original, path)
        shutil.rmtree(destination)
    staging.rename(destination)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
