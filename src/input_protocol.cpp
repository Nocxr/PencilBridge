#include "input_protocol.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

bool ParseDouble(std::string_view text, double& value)
{
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc{} &&
           result.ptr == end &&
           std::isfinite(value);
}

bool ParseInt(std::string_view text, int& value)
{
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool ParseInputEvent(const std::string& message, InputEvent& event)
{
    std::array<std::string_view, 8> parts;
    const std::string_view view(message);
    size_t partIndex = 0;
    size_t start = 0;

    while (partIndex < parts.size())
    {
        const size_t comma = view.find(',', start);
        if (comma == std::string_view::npos)
        {
            parts[partIndex++] = view.substr(start);
            break;
        }

        parts[partIndex++] = view.substr(start, comma - start);
        start = comma + 1;
    }

    if (partIndex != parts.size() ||
        parts[7].data() + parts[7].size() != view.data() + view.size() ||
        parts[0].size() != 1 ||
        parts[1].size() != 1)
    {
        return false;
    }

    event.device = parts[0][0];
    event.phase = parts[1][0];
    if (event.device != 'p' && event.device != 't' && event.device != 'g') return false;
    if (event.phase != 'd' && event.phase != 'm' && event.phase != 'u' && event.phase != 'c' &&
        !(event.device == 'p' && (event.phase == 'h' || event.phase == 'l'))) return false;

    if (!ParseDouble(parts[2], event.x) ||
        !ParseDouble(parts[3], event.y) ||
        !ParseDouble(parts[4], event.pressure) ||
        !ParseInt(parts[5], event.tiltX) ||
        !ParseInt(parts[6], event.tiltY) ||
        !ParseInt(parts[7], event.pointerId))
    {
        return false;
    }

    event.x = std::clamp(event.x, 0.0, 1.0);
    event.y = std::clamp(event.y, 0.0, 1.0);
    event.pressure = std::clamp(event.pressure, 0.0, 1.0);
    event.tiltX = std::clamp(event.tiltX, -90, 90);
    event.tiltY = std::clamp(event.tiltY, -90, 90);
    return true;
}

