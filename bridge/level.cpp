// Dying Light 1 x64, in-process ReShade add-on. Query physics on the game tick.
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <cwchar>
#include "roof.hpp"

// Polymorphic interface names for the game's MSVC cross-DLL RTTI. No game
// methods are called through these declarations; named exports supply the ABI.
class ILevel { public: virtual ~ILevel() = default; };
class IBaseCamera { public: virtual ~IBaseCamera() = default; };
class IGSObject { public: virtual ~IGSObject() = default; };
class IControlObject { public: virtual ~IControlObject() = default; };
class PlayerDI { public: virtual ~PlayerDI() = default; };

namespace {
using viz::Point;
struct Collision {
    Point first, second;
    IControlObject *body;
    int face;
    void *material, *geometry;
    unsigned short flags[2];
};
static_assert(sizeof(Collision) == 0x40 && offsetof(Collision, body) == 0x18);

using Tick = void (*)(ILevel *);
using SetWeather = void (*)(ILevel *, float, float);
Tick tick;
SetWeather set_weather;
IBaseCamera *(*camera)(const ILevel *);
Point *(*position)(const IBaseCamera *, Point *);
float (*rain)(const ILevel *);
float (*ocean)(const ILevel *, const Point &, bool);
bool (*main_level)(const ILevel *);
bool (*frozen)(const ILevel *);
IGSObject *(*object_by_id)(const ILevel *, int);
unsigned char (*ray)(IGSObject *, unsigned char, Collision *, const Point &, Point &,
                     unsigned short, IControlObject *, unsigned, unsigned, int);

struct Climate { ILevel *level; float hour, weather; ULONGLONG received; };
SRWLOCK climate_lock = SRWLOCK_INIT;
Climate climate{};
std::atomic<unsigned> runtimes{0};
std::atomic<std::uint64_t> sample{0}; // timestamp (ms) in upper bits; density in low byte
std::atomic<bool> installed{false};
ULONGLONG next_setup = 0;
SRWLOCK setup_lock = SRWLOCK_INIT;

void observe_weather(ILevel *level, float hour, float weather)
{
    set_weather(level, hour, weather);
    if (hour >= 0 && hour <= 24 && weather >= 0 && weather <= 1) {
        AcquireSRWLockExclusive(&climate_lock);
        climate = {level, hour, weather, GetTickCount64()};
        ReleaseSRWLockExclusive(&climate_lock);
    }
}

float inspect(ILevel *level)
{
    AcquireSRWLockShared(&climate_lock);
    const Climate current = climate;
    ReleaseSRWLockShared(&climate_lock);
    const bool known = current.level == level && GetTickCount64() - current.received < 5000;
    const float precipitation = known ? std::clamp((current.weather - 0.6f) / 0.2f, 0.0f, 1.0f)
                                      : rain(level);
    if (!(precipitation > 0.001f) || !std::isfinite(precipitation))
        return 0;
    auto *view = camera(level);
    if (!view) return 0;
    Point eye{};
    position(view, &eye);
    if (!std::isfinite(eye.x) || !std::isfinite(eye.y) || !std::isfinite(eye.z) ||
        eye.y < ocean(level, eye, false))
        return 0;

    // The ray API gets its physics world through an object in the active level.
    auto *context = dynamic_cast<IGSObject *>(level);
    if (!context) context = dynamic_cast<IGSObject *>(view);
    if (!context) {
        // Some builds expose the level and camera as standalone interfaces.
        // Only cache a numeric ID, never a game object's address between ticks.
        static thread_local int id = 0;
        for (int n = 0; n < 16 && !context; ++n) {
            context = object_by_id(level, id);
            if (!context) id = (id + 1) % 65536;
        }
        if (!context) return 0;
    }
    IControlObject *ignore = nullptr;
    const bool covered = viz::overhead(eye, [&](Point from, Point to) {
        Collision hit{};
        hit.face = -1;
        if (!ray(context, 0x37, &hit, from, to, 0, ignore, 0, 0, 0))
            return false;
        // Ignore the player's head/arms if the descending ray reached the
        // camera itself. A roof above the player is the first hit from the sky.
        if (hit.body && std::abs(to.y - eye.y) < 0.45f && dynamic_cast<PlayerDI *>(hit.body)) {
            ignore = hit.body;
            return false;
        }
        return true;
    });
    if (covered) return 0;

    return viz::rain_density(precipitation, known ? current.hour : -1.0f, known ? current.weather : -1.0f);
}

void after_tick(ILevel *level)
{
    tick(level);
    if (runtimes.load(std::memory_order_relaxed) == 0 || !level)
        return;
    const auto now = GetTickCount64();
    static thread_local ULONGLONG next = 0;
    if (now < next || !main_level(level)) return;
    next = now + 100;
    const float density = frozen(level) ? 0.0f : inspect(level);
    sample.store((now << 8) | static_cast<unsigned>(std::lround(density * 255.0f)),
                 std::memory_order_release);
}

template<class Fn> bool bind(HMODULE engine, const char *name, Fn &fn)
{
    fn = reinterpret_cast<Fn>(GetProcAddress(engine, name));
    return fn != nullptr;
}

bool install(HMODULE engine)
{
    wchar_t path[MAX_PATH]{};
    const DWORD count = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!count || count >= MAX_PATH) return false;
    const auto *base = std::wcsrchr(path, L'\\');
    if (!base || _wcsicmp(base + 1, L"DyingLightGame.exe") != 0)
        return false;
    Tick target_tick{};
    SetWeather target_weather{};
    if (!bind(engine, "?TimerUpdate@ILevel@@QEAAXXZ", target_tick) ||
        !bind(engine, "?SetInGameTimeAndWeather@ILevel@@UEAAXMM@Z", target_weather) ||
        !bind(engine, "?GetActiveCamera@ILevel@@QEBAPEAVIBaseCamera@@XZ", camera) ||
        !bind(engine, "?GetPosition@IBaseCamera@@QEBA?BVvec3@@XZ", position) ||
        !bind(engine, "?IsMainLevel@ILevel@@UEBA_NXZ", main_level) ||
        !bind(engine, "?IsTimerFrozen@ILevel@@QEBA_NXZ", frozen) ||
        !bind(engine, "?GetRainStrength@ILevel@@QEBAMXZ", rain) ||
        !bind(engine, "?GetOceanLevel@ILevel@@QEBAMAEBVvec3@@_N@Z", ocean) ||
        !bind(engine, "?GetObjectByID@ILevel@@QEBAPEAVIGSObject@@H@Z", object_by_id) ||
        !bind(engine, "?Raytrace@IGSObject@@QEAAEEPEAUSCollision@@AEBVvec3@@AEAV3@GPEAVIControlObject@@IIH@Z", ray))
        return false;

    // This private, statically linked MinHook instance owns these two entries.
    if (MH_Initialize() != MH_OK) return false;
    if (MH_CreateHook(reinterpret_cast<void *>(target_tick), reinterpret_cast<void *>(after_tick),
                      reinterpret_cast<void **>(&tick)) != MH_OK ||
        MH_CreateHook(reinterpret_cast<void *>(target_weather), reinterpret_cast<void *>(observe_weather),
                      reinterpret_cast<void **>(&set_weather)) != MH_OK) {
        MH_Uninitialize();
        return false;
    }
    // Keep callback and trampoline storage alive until process exit, including
    // if the render runtime is recreated while a game update is in flight.
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&after_tick), &self) ||
        MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        MH_Uninitialize();
        return false;
    }
    return true;
}
}

void start_weather()
{
    runtimes.fetch_add(1, std::memory_order_relaxed);
}

// Called only after the effect has loaded. Level selection can load engine DLLs
// later than the ReShade runtime. Never install from DllMain or wait for them.
bool connect_weather()
{
    if (installed.load(std::memory_order_acquire)) return true;
    const auto now = GetTickCount64();
    if (!TryAcquireSRWLockExclusive(&setup_lock)) return false;
    if (!installed.load(std::memory_order_relaxed) && now >= next_setup) {
        next_setup = now + 5000;
        if (auto engine = GetModuleHandleW(L"engine_x64_rwdi.dll")) {
            if (install(engine)) installed.store(true, std::memory_order_release);
            else next_setup = ~ULONGLONG{0}; // An incompatible build will not change in this process.
        }
    }
    const bool ready = installed.load(std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&setup_lock);
    return ready;
}

void stop_weather()
{
    runtimes.fetch_sub(1, std::memory_order_relaxed);
    sample.store(0, std::memory_order_release);
}

float lens_density()
{
    const auto value = sample.load(std::memory_order_acquire);
    return value && GetTickCount64() - (value >> 8) <= 250 ? (value & 255u) / 255.0f : 0.0f;
}
