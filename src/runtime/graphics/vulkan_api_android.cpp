#include "gpu/vulkan_api.h"

#include <dlfcn.h>

namespace gpu {

#define VK_DEFINE_FUNCTION(name) PFN_##name name = nullptr;
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
VK_GLOBAL_FUNCTIONS(VK_DEFINE_FUNCTION)
VK_INSTANCE_FUNCTIONS(VK_DEFINE_FUNCTION)
VK_DEVICE_REQUIRED_FUNCTIONS(VK_DEFINE_FUNCTION)
VK_DEVICE_OPTIONAL_FUNCTIONS(VK_DEFINE_FUNCTION)
#undef VK_DEFINE_FUNCTION

bool LoadVulkan() {
    static void* lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return false;
    vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
    if (!vkGetInstanceProcAddr) return false;
#define VK_LOAD_GLOBAL(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(nullptr, #name));
    VK_GLOBAL_FUNCTIONS(VK_LOAD_GLOBAL)
#undef VK_LOAD_GLOBAL
    return vkCreateInstance && vkEnumerateInstanceExtensionProperties;
}

void LoadInstanceFunctions(VkInstance instance) {
#define VK_LOAD_INSTANCE(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(instance, #name));
    VK_INSTANCE_FUNCTIONS(VK_LOAD_INSTANCE)
#undef VK_LOAD_INSTANCE
}

const char* LoadDeviceFunctions(VkDevice device) {
    const char* missing = nullptr;
#define VK_LOAD_REQ(name)                                                        \
    name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name));     \
    if (!name && !missing) missing = #name;
    VK_DEVICE_REQUIRED_FUNCTIONS(VK_LOAD_REQ)
#undef VK_LOAD_REQ
#define VK_LOAD_OPT(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name));
    VK_DEVICE_OPTIONAL_FUNCTIONS(VK_LOAD_OPT)
#undef VK_LOAD_OPT
    return missing;
}

}  // namespace gpu
