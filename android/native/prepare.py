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
    inputs = [Path(__file__), *platform_sources]
    digest = hashlib.sha256()
    digest.update(next(source.glob(".source-*")).name.encode())
    for path in inputs:
        digest.update(path.read_bytes())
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
        if (noxsdl::android::cameraEnabled(app)) app.camera.zoom *= noxsdl::android::touch.camera.zoom;
#endif""")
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
    replace(staging, "noxsdl/src/main.cpp", "    const PadSteer steer = padSteer(app);",
            """    auto steer = padSteer(app);
#if defined(SDL_PLATFORM_ANDROID)
    steer = noxsdl::android::steerTouch(app, steer);
    const bool touchAttack = std::exchange(noxsdl::android::touch.attack, false);
#else
    constexpr bool touchAttack = false;
#endif""")
    replace(staging, "noxsdl/src/main.cpp", "    client.holdAction(keysFree && app.input && app.input->held(kAction));",
            "    client.holdAction(keysFree && (touchAttack || (app.input && app.input->held(kAction))));")
    replace(staging, "noxsdl/src/main.cpp", "    if (steer == PadSteer::None && mouseAims) { // (the pad's cursor point is padSteer's)",
            "    if (steer == PadSteer::None && mouseAims && !touchAttack) { // (the pad's cursor point is padSteer's)")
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
        return std::max(base, std::min({fit, height / 390.0f, base * 1.5f}));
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
