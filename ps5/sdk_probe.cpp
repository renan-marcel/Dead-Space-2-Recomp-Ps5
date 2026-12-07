#include <ps5platform/kernel.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <type_traits>

#if !defined(__PROSPERO__) || !defined(__x86_64__)
#error "This probe requires the x86-64 Prospero compiler target"
#endif

static_assert(sizeof(void*) == 8);
static_assert(std::is_function_v<std::remove_pointer_t<PFN_vkCreateDisplayPlaneSurfaceKHR>>);
static_assert(std::is_same_v<decltype(sceKernelGetDirectMemorySize()), std::int64_t>);

extern "C" std::int64_t ds2_ps5_probe_direct_memory_size() {
  return sceKernelGetDirectMemorySize();
}
