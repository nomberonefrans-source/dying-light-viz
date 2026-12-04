// ReShade add-on for the Windows DX11 renderer.
#include <reshade.hpp>
void start_weather();
bool connect_weather();
void stop_weather();
float lens_density();

using namespace reshade;
using namespace reshade::api;

namespace {
struct __declspec(uuid("a9662095-d283-48c7-9f6e-0dd6b26760ce")) UniformCache {
    effect_uniform_variable rain{};
};

void init_runtime(effect_runtime *runtime)
{
    runtime->create_private_data<UniformCache>();
    start_weather();
}

void reload_uniform(effect_runtime *runtime)
{
    if (auto *cache = runtime->get_private_data<UniformCache>())
        cache->rain = runtime->find_uniform_variable("DyingLightViz.fx", "LensRain");
}

void destroy_runtime(effect_runtime *runtime)
{
    if (runtime->get_private_data<UniformCache>()) {
        stop_weather();
        runtime->destroy_private_data<UniformCache>();
    }
}

void before_effects(effect_runtime *runtime, command_list *, resource_view, resource_view)
{
    const auto *cache = runtime->get_private_data<UniformCache>();
    if (cache && cache->rain.handle != 0) {
        const float density = connect_weather() ? lens_density() : 0.0f;
        runtime->set_uniform_value_float(cache->rain, &density, 1);
    }
}
}

extern "C" {
__declspec(dllexport) const char *NAME = "Dying Light Viz";
__declspec(dllexport) const char *DESCRIPTION = "Drives lens rain from Dying Light weather and overhead collision geometry.";
}

extern "C" __declspec(dllexport) bool AddonInit(HMODULE module, HMODULE reshade_module)
{
    if (!register_addon(module, reshade_module)) return false;
    register_event<addon_event::init_effect_runtime>(init_runtime);
    register_event<addon_event::reshade_reloaded_effects>(reload_uniform);
    register_event<addon_event::destroy_effect_runtime>(destroy_runtime);
    register_event<addon_event::reshade_begin_effects>(before_effects);
    return true;
}

extern "C" __declspec(dllexport) void AddonUninit(HMODULE module, HMODULE reshade_module)
{
    unregister_event<addon_event::reshade_begin_effects>(before_effects);
    unregister_event<addon_event::destroy_effect_runtime>(destroy_runtime);
    unregister_event<addon_event::reshade_reloaded_effects>(reload_uniform);
    unregister_event<addon_event::init_effect_runtime>(init_runtime);
    unregister_addon(module, reshade_module);
}
