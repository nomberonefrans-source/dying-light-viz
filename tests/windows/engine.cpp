// Minimal world used only by the Windows regression test. No game data.
#include <windows.h>
#include "../../bridge/roof.hpp"

class IGSObject { public: virtual ~IGSObject() = default; };
class ILevel { public: virtual ~ILevel() = default; };
class IBaseCamera { public: virtual ~IBaseCamera() = default; };
class Level : public ILevel, public IGSObject {} world;
IBaseCamera view;
using viz::Point;
int scenario = 0, rays = 0;
volatile LONG updates = 0;
extern "C" {
__declspec(dllexport) void *test_level() { return static_cast<ILevel *>(&world); }
__declspec(dllexport) void test_scene(int mode) { scenario = mode; rays = 0; }
__declspec(dllexport) int test_rays() { return rays; }
void tick(ILevel *) { InterlockedIncrement(&updates); }
void set_weather(ILevel *, float, float) { InterlockedDecrement(&updates); }
IBaseCamera *camera(ILevel *) { return scenario == 0 ? nullptr : &view; }
Point *position(IBaseCamera *, Point *p) { *p = {scenario == 2 ? 4.0f : 0.0f, 1.7f, 0}; return p; }
bool is_main(ILevel *) { return true; }
bool frozen(ILevel *) { return scenario == 3; }
float rain(ILevel *) { return 1; }
float ocean(ILevel *, const Point &, bool) { return -10000; }
IGSObject *object_by_id(ILevel *, int id) { return id == 0 ? &world : nullptr; }
unsigned char ray(IGSObject *, unsigned char, void *, const Point &from, Point &to,
                  unsigned short, void *, unsigned, unsigned, int)
{
    ++rays;
    return from.x == to.x && from.z == to.z && from.x < 2 && from.y > 15 && to.y < 15;
}
}
