#pragma once
#include <algorithm>
#include <cmath>

namespace viz {
struct Point { float x, y, z; };

inline float rain_density(float precipitation, float hour, float climate)
{
    if (!(precipitation > 0.001f) || !std::isfinite(precipitation))
        return 0.0f;
    const bool night = hour >= 0.0f && hour <= 24.0f && (hour >= 21.0f || hour < 6.0f);
    const float storm = climate >= 0.0f ? std::clamp((climate - 0.8f) / 0.2f, 0.0f, 1.0f)
                                         : std::clamp((precipitation - 0.75f) * 4, 0.0f, 1.0f);
    return std::min(1.0f, precipitation * (0.4f + 0.4f * storm + (night ? 0.2f : 0.0f)));
}

// Test both face windings. Trace returns true for a blocking surface, and can
// retain the local player's collider to ignore on the return segment.
template<class Trace> bool overhead(Point eye, Trace trace)
{
    Point head = eye;
    head.y += 0.015f;
    Point sky = head;
    sky.y += 1024.0f;
    return trace(sky, head) || trace(head, sky);
}
}
