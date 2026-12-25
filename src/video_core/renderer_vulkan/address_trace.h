#pragma once
// Remembers which Vulkan object had which GPU addresses, to name the one a lost device tripped over.
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include "common/logging/log.h"
#include "video_core/renderer_vulkan/vk_common.h"

namespace Vulkan::AddressTrace {
struct Entry {
    u64 base;
    u64 size;
    u64 handle;
    vk::ObjectType type;
    bool bound;
    u64 number;
};
inline std::mutex mutex;
inline std::deque<Entry> entries;
inline std::unordered_map<u64, std::string> names;
inline u64 counter = 0;

inline void Name(vk::ObjectType type, u64 handle, std::string_view name) {
    if (type != vk::ObjectType::eImage && type != vk::ObjectType::eBuffer) {
        return;
    }
    std::scoped_lock lock{mutex};
    if (names.size() > 200000) {
        names.clear();
    }
    names[handle] = name;
}

inline VKAPI_ATTR VkBool32 VKAPI_CALL Callback(VkDebugUtilsMessageSeverityFlagBitsEXT,
                                               VkDebugUtilsMessageTypeFlagsEXT,
                                               const VkDebugUtilsMessengerCallbackDataEXT* data,
                                               void*) {
    const auto* next = static_cast<const VkBaseInStructure*>(data->pNext);
    while (next && next->sType != VK_STRUCTURE_TYPE_DEVICE_ADDRESS_BINDING_CALLBACK_DATA_EXT) {
        next = next->pNext;
    }
    if (!next) {
        return VK_FALSE;
    }
    const auto* binding = reinterpret_cast<const VkDeviceAddressBindingCallbackDataEXT*>(next);
    Entry entry{.base = binding->baseAddress,
                .size = binding->size,
                .bound = binding->bindingType == VK_DEVICE_ADDRESS_BINDING_TYPE_BIND_EXT};
    if (data->objectCount > 0) {
        entry.handle = data->pObjects[0].objectHandle;
        entry.type = static_cast<vk::ObjectType>(data->pObjects[0].objectType);
    }
    std::scoped_lock lock{mutex};
    entry.number = ++counter;
    entries.push_back(entry);
    if (entries.size() > 400000) {
        entries.pop_front();
    }
    return VK_FALSE;
}

inline void Install(vk::Instance instance) {
    static VkDebugUtilsMessengerEXT messenger{};
    const VkDebugUtilsMessengerCreateInfoEXT info{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT,
        .pfnUserCallback = Callback,
    };
    const auto create = VULKAN_HPP_DEFAULT_DISPATCHER.vkCreateDebugUtilsMessengerEXT;
    if (create != nullptr && messenger == VK_NULL_HANDLE) {
        create(static_cast<VkInstance>(instance), &info, nullptr, &messenger);
    }
}

/// Objects that have or had the address, and the closest ones that end before it.
inline void Report(u64 address) {
    std::scoped_lock lock{mutex};
    const auto print = [&](const char* what, const Entry& entry) {
        const auto name = names.find(entry.handle);
        LOG_CRITICAL(Render_Vulkan, "    {} {} {} {:#x} at {:#x} size {:#x} ({} of {}) '{}'", what,
                     entry.bound ? "bound" : "released", vk::to_string(entry.type), entry.handle,
                     entry.base, entry.size, entry.number, counter,
                     name != names.end() ? name->second : std::string{});
    };
    int left = 12;
    for (auto it = entries.rbegin(); it != entries.rend() && left > 0; ++it) {
        if (address >= it->base && address - it->base < it->size) {
            print("in", *it);
            --left;
        }
    }
    const Entry* before[4]{};
    for (const Entry& entry : entries) {
        if (entry.base + entry.size > address) {
            continue;
        }
        for (int i = 0; i < 4; ++i) {
            if (!before[i] || entry.base + entry.size >= before[i]->base + before[i]->size) {
                for (int j = 3; j > i; --j) {
                    before[j] = before[j - 1];
                }
                before[i] = &entry;
                break;
            }
        }
    }
    for (const Entry* entry : before) {
        if (entry) {
            print("before", *entry);
        }
    }
    if (entries.empty()) {
        LOG_CRITICAL(Render_Vulkan, "    the driver has not said what lives where");
    }
}
} // namespace Vulkan::AddressTrace
