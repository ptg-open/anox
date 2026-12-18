#pragma once

#include "accessibility.hpp"

namespace noxsdl::android {

// This is the zoom used by the last layout, shared by rendering and hit testing.
inline float interfaceZoom = 1.0f;
// Last line of an enlarged message stays above the touch combat row.
inline float messageCeiling = 0.0f;
inline float messageWidth = 0.0f;

inline float baseHudScale(int width, int height)
{
    const float base = std::max(1.0f, std::min(width / 800.0f, height / 600.0f));
    return a11y::interfaceScale(base, width, height, a11y::current().interfaceSize);
}

inline float fittedZoom(float base, float fit, float zoom)
{
    return std::min(base * zoom, std::max(base, fit));
}

inline float nativeHudScale(int width, int height, float zoom = interfaceZoom)
{
    return fittedZoom(baseHudScale(width, height), std::min(width / 640.0f, height / 480.0f), zoom);
}

inline float screenTextScale(int width, int height)
{
    return baseHudScale(width, height) * a11y::textScale() * interfaceZoom;
}

} // namespace noxsdl::android
