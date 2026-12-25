#include <vulkan/vulkan.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

void* loader_symbol(const char* name)
{
#ifdef _WIN32
    static const HMODULE lib = LoadLibraryW(L"vulkan-1.dll");
    return lib ? reinterpret_cast<void*>(GetProcAddress(lib, name)) : nullptr;
#else
    static void* const lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    return lib ? dlsym(lib, name) : nullptr;
#endif
}

template <typename F> F resolve(const char* name)
{
    return reinterpret_cast<F>(loader_symbol(name));
}

}

#define FFX_VK_FORWARD(ret, name, params, args, fallback)                               \
    extern "C" VKAPI_ATTR ret VKAPI_CALL name params                                    \
    {                                                                                   \
        static const PFN_##name fn = resolve<PFN_##name>(#name);                        \
        if (!fn) return fallback;                                                       \
        return fn args;                                                                 \
    }

#define FFX_VK_FORWARD_VOID(name, params, args)                                         \
    extern "C" VKAPI_ATTR void VKAPI_CALL name params                                   \
    {                                                                                   \
        static const PFN_##name fn = resolve<PFN_##name>(#name);                        \
        if (!fn) return;                                                                \
        fn args;                                                                        \
    }

FFX_VK_FORWARD(PFN_vkVoidFunction, vkGetDeviceProcAddr, (VkDevice device, const char* pName), (device, pName), nullptr)
FFX_VK_FORWARD_VOID(vkGetPhysicalDeviceProperties, (VkPhysicalDevice gpu, VkPhysicalDeviceProperties* out), (gpu, out))
FFX_VK_FORWARD_VOID(vkGetPhysicalDeviceProperties2, (VkPhysicalDevice gpu, VkPhysicalDeviceProperties2* out), (gpu, out))
FFX_VK_FORWARD_VOID(vkGetPhysicalDeviceFeatures, (VkPhysicalDevice gpu, VkPhysicalDeviceFeatures* out), (gpu, out))
FFX_VK_FORWARD_VOID(vkGetPhysicalDeviceFeatures2, (VkPhysicalDevice gpu, VkPhysicalDeviceFeatures2* out), (gpu, out))
FFX_VK_FORWARD_VOID(vkGetPhysicalDeviceMemoryProperties, (VkPhysicalDevice gpu, VkPhysicalDeviceMemoryProperties* out), (gpu, out))
FFX_VK_FORWARD(VkResult, vkEnumerateDeviceExtensionProperties, (VkPhysicalDevice gpu, const char* layer, uint32_t* count, VkExtensionProperties* out),
               (gpu, layer, count, out), VK_ERROR_INITIALIZATION_FAILED)
FFX_VK_FORWARD(VkResult, vkCreateBuffer, (VkDevice device, const VkBufferCreateInfo* info, const VkAllocationCallbacks* alloc, VkBuffer* out),
               (device, info, alloc, out), VK_ERROR_INITIALIZATION_FAILED)
