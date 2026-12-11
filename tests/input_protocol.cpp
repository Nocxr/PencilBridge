#include "input_protocol.h"
#include <iostream>

int main()
{
    InputEvent e;
    int failures = 0;
    auto check = [&](bool condition, const char* name) {
        if (!condition) { std::cerr << name << '\n'; ++failures; }
    };
    check(ParseInputEvent("p,d,0.25,0.5,0.72,-8,14,23", e) &&
          e.device == 'p' && e.phase == 'd' && e.pointerId == 23 &&
          e.x == 0.25 && e.y == 0.5 && e.pressure == 0.72 && e.tiltX == -8, "normal pen");
    check(ParseInputEvent("p,h,0,1,0,0,0,1", e), "hover");
    check(ParseInputEvent("p,l,0,1,0,0,0,1", e), "hover exit");
    check(ParseInputEvent("g,c,-1,2,3,-100,100,7", e) &&
          e.x == 0 && e.y == 1 && e.pressure == 1 && e.tiltX == -90 && e.tiltY == 90, "clamp");
    check(!ParseInputEvent("p,d,0,0,1,0,0,1,extra", e), "reject trailing field");
    check(!ParseInputEvent("p,d,0,0,1,0,0,1,", e), "reject trailing comma");
    check(!ParseInputEvent("p,d,nan,0,1,0,0,1", e), "reject nonfinite");
    check(!ParseInputEvent("p,d,0,0,1,0,0", e), "reject short packet");
    check(!ParseInputEvent("x,d,0,0,1,0,0,1", e), "reject device");
    check(!ParseInputEvent("p,x,0,0,1,0,0,1", e), "reject phase");
    check(!ParseInputEvent("t,h,0,0,1,0,0,1", e), "reject touch hover");
    return failures ? 1 : 0;
}
