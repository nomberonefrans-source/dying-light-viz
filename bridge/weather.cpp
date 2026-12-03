// ReShade add-on for the Windows DX11 renderer.
#include <reshade.hpp>
#include <atomic>
#include <cmath>

using namespace reshade;
using namespace reshade::api;

namespace {
std::atomic<int> pending_level{0};

struct __declspec(uuid("a9662095-d283-48c7-9f6e-0dd6b26760ce")) UniformCache {
    effect_uniform_variable rain{};
};

void init_runtime(effect_runtime *runtime)
{
    runtime->create_private_data<UniformCache>();
}

void reload_uniform(effect_runtime *runtime)
{
    runtime->get_private_data<UniformCache>()->rain =
        runtime->find_uniform_variable("DyingLightViz.fx", "LensRain");
}

void destroy_runtime(effect_runtime *runtime)
{
    runtime->destroy_private_data<UniformCache>();
}

bool on_clear(command_list *commands, resource_view target, const float color[4],
              uint32_t, const rect *)
{
    // Compare the signature first. Ordinary game clears need no resource lookup.
    constexpr float epsilon = 0.003f;
    if (std::abs(color[0] - 0.2f) > epsilon ||
        std::abs(color[1] - 0.6f) > epsilon ||
        std::abs(color[3] - 0.8f) > epsilon)
        return false;

    auto *device = commands->get_device();
    const auto desc = device->get_resource_desc(device->get_resource_from_view(target));
    if (desc.type == resource_type::texture_2d && desc.texture.width == 4 &&
        desc.texture.height == 1) {
        const int level = static_cast<int>(std::round(color[2] * 5.0f));
        if (level == 0 || (level >= 2 && level <= 5))
            pending_level.store(level, std::memory_order_relaxed);
    }
    return false;
}

void before_effects(effect_runtime *runtime, command_list *, resource_view, resource_view)
{
    const auto rain = runtime->get_private_data<UniformCache>()->rain;
    if (rain.handle != 0) {
        const float density = 0.2f * pending_level.load(std::memory_order_relaxed);
        runtime->set_uniform_value_float(rain, &density, 1);
    }
}

void end_frame(effect_runtime *)
{
    // A loading screen or menu may not render the scene depth pass at all.
    pending_level.store(0, std::memory_order_relaxed);
}
}

extern "C" {
__declspec(dllexport) const char *NAME = "Dying Light Viz";
__declspec(dllexport) const char *DESCRIPTION = "Drives lens rain from the Dying Light weather pass.";
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        if (!register_addon(module))
            return FALSE;
        register_event<addon_event::init_effect_runtime>(init_runtime);
        register_event<addon_event::reshade_reloaded_effects>(reload_uniform);
        register_event<addon_event::destroy_effect_runtime>(destroy_runtime);
        register_event<addon_event::clear_render_target_view>(on_clear);
        register_event<addon_event::reshade_begin_effects>(before_effects);
        register_event<addon_event::reshade_present>(end_frame);
    } else if (reason == DLL_PROCESS_DETACH) {
        unregister_event<addon_event::reshade_present>(end_frame);
        unregister_event<addon_event::reshade_begin_effects>(before_effects);
        unregister_event<addon_event::clear_render_target_view>(on_clear);
        unregister_event<addon_event::destroy_effect_runtime>(destroy_runtime);
        unregister_event<addon_event::reshade_reloaded_effects>(reload_uniform);
        unregister_event<addon_event::init_effect_runtime>(init_runtime);
        unregister_addon(module);
    }
    return TRUE;
}
