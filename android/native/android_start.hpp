#pragma once

#include <SDL3/SDL.h>

#include <filesystem>

namespace noxsdl::android {

inline bool prepareProcess()
{
    const char* storage = SDL_GetAndroidInternalStoragePath();
    if (!storage) {
        SDL_Log("Cannot find Android private storage: %s", SDL_GetError());
        return false;
    }
    std::error_code error;
    std::filesystem::current_path(std::filesystem::path(storage) / "engine", error);
    if (error) {
        SDL_Log("Cannot open Android engine resources: %s", error.message().c_str());
        return false;
    }
    return true;
}

} // namespace noxsdl::android
