#pragma once
#include <string>
#include <string_view>

struct InputEvent
{
    char device = '\0';
    char phase = '\0';
    double x = 0.0;
    double y = 0.0;
    double pressure = 0.0;
    int tiltX = 0;
    int tiltY = 0;
    int pointerId = 0;
};

bool ParseDouble(std::string_view text, double& value);
bool ParseInt(std::string_view text, int& value);
bool ParseInputEvent(const std::string& message, InputEvent& event);
