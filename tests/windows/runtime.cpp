#include <windows.h>
#include <cassert>
#include <cmath>
bool connect_weather();
void start_weather();
void stop_weather();
float lens_density();

template<class T> T api(HMODULE dll, const char *name)
{
    auto f = reinterpret_cast<T>(GetProcAddress(dll, name));
    assert(f);
    return f;
}

int main()
{
    // The engine can arrive after ReShade at the campaign selector.
    start_weather();
    assert(!connect_weather() && lens_density() == 0);
    HMODULE engine = LoadLibraryW(L"engine_x64_rwdi.dll");
    assert(engine);
    Sleep(5100);
    assert(connect_weather());
    auto tick = api<void (*)(void *)>(engine, "?TimerUpdate@ILevel@@QEAAXXZ");
    auto set_weather = api<void (*)(void *, float, float)>(engine, "?SetInGameTimeAndWeather@ILevel@@UEAAXMM@Z");
    auto scene = api<void (*)(int)>(engine, "test_scene");
    auto rays = api<int (*)()>(engine, "test_rays");
    void *level = api<void *(*)()>(engine, "test_level")();
    auto step = [&](int mode, float hour, float weather) {
        scene(mode);
        set_weather(level, hour, weather);
        Sleep(110);
        tick(level);
        return lens_density();
    };
    assert(step(0, 12, .8f) == 0 && rays() == 0); // loading, no camera
    const float day = step(2, 12, .8f);
    assert(day > .38f && day < .42f && rays() == 2); // open sky next to bridge
    assert(step(1, 12, .8f) == 0 && rays() == 1); // under untagged bridge
    assert(step(2, 23, .8f) > day);
    assert(step(2, 23, 1) > .98f);
    assert(step(2, 23, .2f) == 0 && rays() == 0);
    assert(step(3, 23, 1) == 0 && rays() == 0); // frozen level
    assert(step(2, 12, 1) > 0);
    Sleep(280);
    assert(lens_density() == 0); // world unloaded, no new ticks
    stop_weather();
    assert(step(2, 12, 1) == 0 && rays() == 0);
}
