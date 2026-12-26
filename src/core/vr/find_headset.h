// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// "--find-headset <out>": asks the OpenXR runtime of this machine for its headset, as a title's
// start does, and writes the answer for launchers. No title is started and no session is made.
//
// Three lines: found, none, no-runtime, no-vulkan or error; the runtime; the headset.

#pragma once

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <openxr/openxr.h>

namespace Core::Vr {

inline bool WriteHeadset(const std::filesystem::path& to) {
    std::string answer = "error";
    std::string runtime;
    std::string headset;
    const auto ask = [&] {
        uint32_t count = 0;
        const XrResult first =
            xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr);
        if (XR_FAILED(first)) {
            if (first == XR_ERROR_RUNTIME_UNAVAILABLE) {
                answer = "no-runtime";
            }
            return;
        }
        std::vector<XrExtensionProperties> offered(count, {XR_TYPE_EXTENSION_PROPERTIES});
        if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, count, &count,
                                                             offered.data()))) {
            return;
        }
        // (By its name: the header that has it wants Vulkan's as well.)
        const char* const vulkan = "XR_KHR_vulkan_enable";
        const bool has_vulkan = std::ranges::any_of(offered, [&](const auto& property) {
            return std::strcmp(property.extensionName, vulkan) == 0;
        });
        if (!has_vulkan) {
            answer = "no-vulkan";
            return;
        }
        XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(info.applicationInfo.applicationName, "shadPS4");
        info.applicationInfo.applicationVersion = 1;
        std::strcpy(info.applicationInfo.engineName, "shadPS4");
        info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        info.enabledExtensionCount = 1;
        info.enabledExtensionNames = &vulkan;
        XrInstance instance = XR_NULL_HANDLE;
        const XrResult made = xrCreateInstance(&info, &instance);
        if (XR_FAILED(made)) {
            if (made == XR_ERROR_RUNTIME_UNAVAILABLE) {
                answer = "no-runtime";
            }
            return;
        }
        XrInstanceProperties about{XR_TYPE_INSTANCE_PROPERTIES};
        if (XR_SUCCEEDED(xrGetInstanceProperties(instance, &about))) {
            runtime = about.runtimeName;
        }
        XrSystemGetInfo wanted{XR_TYPE_SYSTEM_GET_INFO};
        wanted.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId system = XR_NULL_SYSTEM_ID;
        const XrResult result = xrGetSystem(instance, &wanted, &system);
        if (result == XR_ERROR_FORM_FACTOR_UNAVAILABLE) {
            answer = "none";
        } else if (XR_SUCCEEDED(result)) {
            answer = "found";
            XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
            if (XR_SUCCEEDED(xrGetSystemProperties(instance, system, &properties))) {
                headset = properties.systemName;
            }
        }
        xrDestroyInstance(instance);
    };
    ask();
    std::ofstream out{to, std::ios::binary | std::ios::trunc};
    out << answer << '\n' << runtime << '\n' << headset << '\n';
    out.close();
    return out.good();
}

} // namespace Core::Vr
