#include "input_protocol.h"
#include <iostream>
int main()
{
    int failures = 0;
    auto check = [&](bool condition, const char* label) {
        if (!condition) { std::cerr << label << '\n'; ++failures; }
    };
    InputEvent event{};
    check(ParseInputEvent("p,d,0.25,0.5,0.72,-8,14,23", event), "valid pen");
    check(event.device == 'p' && event.phase == 'd' && event.pointerId == 23 && event.tiltX == -8, "fields");
    check(ParseInputEvent("p,h,1.2,-1,2,100,-100,3", event), "hover and clamping");
    check(event.x == 1 && event.y == 0 && event.pressure == 1 && event.tiltX == 90 && event.tiltY == -90, "clamps");
    check(ParseInputEvent("g,u,0.2,0.3,0,0,0,1", event), "gesture release");
    check(!ParseInputEvent("t,h,0,0,0,0,0,1", event), "unsupported hover");
    check(!ParseInputEvent("p,d,nan,0,0,0,0,1", event), "nonfinite");
    check(!ParseInputEvent("p,d,0,0,0,0,0,1,2", event), "extra field");
    check(!ParseInputEvent("p,d,0,0,0,0,0,1,", event), "trailing comma");
    check(!ParseInputEvent("p,d,0,0,0,0,0", event), "missing field");
    check(!ParseInputEvent("p,x,0,0,0,0,0,1", event), "invalid phase");
    check(!ParseInputEvent("q,d,0,0,0,0,0,1", event), "invalid device");
    return failures ? 1 : 0;
}
