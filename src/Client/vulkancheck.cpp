#include "vulkancheck.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <cstdio>
#include <cstdlib>
#include <iostream>
#endif
#include <vulkan/vulkan.h>
#include <cstring>
#include <string>
#include <vector>

namespace Tomulo::VulkanCheck {
    namespace {
        // The instance extensions a window can be drawn through (GLFW picks the one that fits the desktop).
#ifdef _WIN32
        const char* const WindowExtensions[] = {"VK_KHR_win32_surface"};
        const char* const NoWindowExtension = "The installed Vulkan driver cannot draw to a window (VK_KHR_win32_surface is missing).";
        const char* const NoDriver = "The graphics driver is too old for Vulkan (incompatible driver).";
#else
        const char* const WindowExtensions[] = {"VK_KHR_xcb_surface", "VK_KHR_xlib_surface", "VK_KHR_wayland_surface"};
        const char* const NoWindowExtension = "The Vulkan loader cannot draw to a window (no VK_KHR_xcb_surface, VK_KHR_xlib_surface or VK_KHR_wayland_surface).";
        // (On Linux the loader says this when it finds no driver at all: nothing in /usr/share/vulkan/icd.d.)
        const char* const NoDriver = "No Vulkan driver is installed for the graphics card, or it is too old.";
#endif

        // Empty when Vulkan is usable through getProc, else what is wrong.
        std::string problemWith(PFN_vkGetInstanceProcAddr getProc) {
            auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(getProc(nullptr, "vkCreateInstance"));
            if (!createInstance) return "The Vulkan loader is damaged (no vkCreateInstance).";

            // The window surface extensions the game needs from the instance.
            auto enumInstanceExt = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(getProc(nullptr, "vkEnumerateInstanceExtensionProperties"));
            uint32_t extCount = 0;
            std::vector<VkExtensionProperties> exts;
            if (enumInstanceExt && enumInstanceExt(nullptr, &extCount, nullptr) == VK_SUCCESS) {
                exts.resize(extCount);
                enumInstanceExt(nullptr, &extCount, exts.data());
            }
            auto hasInstanceExt = [&](const char* name) {
                for (const auto& e : exts) if (std::strcmp(e.extensionName, name) == 0) return true;
                return false;
            };
            const char* window = nullptr;
            for (const char* name : WindowExtensions) {
                if (hasInstanceExt(name)) {
                    window = name;
                    break;
                }
            }
            if (!hasInstanceExt("VK_KHR_surface") || window == nullptr) {
                return NoWindowExtension;
            }

            const char* wanted[] = {"VK_KHR_surface", window};
            VkApplicationInfo app{};
            app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
            app.apiVersion = VK_API_VERSION_1_0;
            VkInstanceCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
            info.pApplicationInfo = &app;
            info.enabledExtensionCount = 2;
            info.ppEnabledExtensionNames = wanted;
            VkInstance instance = VK_NULL_HANDLE;
            VkResult made = createInstance(&info, nullptr, &instance);
            if (made == VK_ERROR_INCOMPATIBLE_DRIVER) return NoDriver;
            if (made != VK_SUCCESS) return "Vulkan could not start (error " + std::to_string(static_cast<int>(made)) + "): the graphics driver is missing or broken.";

            std::string result;
            auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(getProc(instance, "vkDestroyInstance"));
            auto enumDevices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(getProc(instance, "vkEnumeratePhysicalDevices"));
            auto enumDeviceExt = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(getProc(instance, "vkEnumerateDeviceExtensionProperties"));
            uint32_t deviceCount = 0;
            if (!enumDevices || !enumDeviceExt || enumDevices(instance, &deviceCount, nullptr) != VK_SUCCESS || deviceCount == 0) {
                result = "No graphics card with a Vulkan driver was found.";
            } else {
                std::vector<VkPhysicalDevice> devices(deviceCount);
                enumDevices(instance, &deviceCount, devices.data());
                bool anyDraws = false;
                for (VkPhysicalDevice device : devices) {
                    uint32_t count = 0;
                    enumDeviceExt(device, nullptr, &count, nullptr);
                    std::vector<VkExtensionProperties> list(count);
                    enumDeviceExt(device, nullptr, &count, list.data());
                    for (const auto& e : list) {
                        if (std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) anyDraws = true;
                    }
                }
                if (!anyDraws) result = "The graphics card's Vulkan driver cannot present to a window (VK_KHR_swapchain is missing).";
            }
            if (destroy) destroy(instance, nullptr);
            return result;
        }
    }
}

#ifdef _WIN32
namespace Tomulo::VulkanCheck {
    namespace {
        struct Card {
            std::string name;
            std::string vendorUrl;
        };

        // The graphics cards Windows knows of (by PCI vendor id), with where their drivers come from.
        std::vector<Card> installedCards() {
            std::vector<Card> cards;
            DISPLAY_DEVICEA display{};
            display.cb = sizeof(display);
            for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &display, 0); i++, display.cb = sizeof(display)) {
                std::string id = display.DeviceID;
                Card card;
                card.name = display.DeviceString;
                if (id.find("VEN_10DE") != std::string::npos) card.vendorUrl = "https://www.nvidia.com/Download/index.aspx";
                else if (id.find("VEN_1002") != std::string::npos) card.vendorUrl = "https://www.amd.com/en/support/download/drivers.html";
                else if (id.find("VEN_8086") != std::string::npos) card.vendorUrl = "https://www.intel.com/content/www/us/en/download-center/home.html";
                cards.push_back(card);
            }
            return cards;
        }

        // Empty when Vulkan is usable, else what is wrong.
        std::string problem() {
            HMODULE loader = LoadLibraryA("vulkan-1.dll");
            if (!loader) return "The Vulkan loader (vulkan-1.dll) is not installed. It comes with the graphics driver.";
            auto getProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader, "vkGetInstanceProcAddr"));
            if (!getProc) return "vulkan-1.dll is damaged (no vkGetInstanceProcAddr).";
            return problemWith(getProc);
        }
    }

    bool ensureAvailable() {
        const std::string wrong = problem();
        if (wrong.empty()) return true;

        std::vector<Card> cards = installedCards();
        std::string url = "ms-settings:windowsupdate";
        std::string cardList;
        for (const Card& card : cards) {
            cardList += "  - " + card.name + "\n";
            if (!card.vendorUrl.empty() && url == "ms-settings:windowsupdate") url = card.vendorUrl;
        }
        const bool vendorPage = url.rfind("https://", 0) == 0;

        std::string text = "Hiili needs a Vulkan graphics driver, and this PC does not have a working one.\n\n" + wrong + "\n\n";
        if (!cardList.empty()) text += "Graphics card(s) found:\n" + cardList + "\n";
        text += vendorPage
            ? "Open the driver download page for your card now? You install the driver there yourself; Hiili installs nothing."
            : "Open Windows Update now, to look for a graphics driver? Hiili installs nothing itself.";
        const int answer = MessageBoxA(nullptr, text.c_str(), "Hiili: graphics driver needed", MB_YESNO | MB_ICONWARNING);
        if (answer == IDYES) {
            ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        return false;
    }
}
#else
namespace Tomulo::VulkanCheck {
    bool ensureAvailable() {
        // (The game is linked to libvulkan.so.1, so the loader is here: without it the system would not have started the
        // game, and the package's launcher says what to install.)
        const std::string wrong = problemWith(vkGetInstanceProcAddr);
        if (wrong.empty()) return true;

        std::cerr << "Hiili needs a Vulkan graphics driver, and this computer does not have a working one.\n"
                  << wrong << "\n"
                  << "Install your distribution's Vulkan driver for the graphics card (Mesa's for AMD and Intel, NVIDIA's own for NVIDIA)." << std::endl;
        // The launcher (packaging/linux/launcher.sh) shows it in a window, with what to install on this distribution.
        if (const char* path = std::getenv("HIILI_VULKAN_REASON_FILE")) {
            if (std::FILE* file = std::fopen(path, "w")) {
                std::fputs(wrong.c_str(), file);
                std::fclose(file);
            }
        }
        return false;
    }
}
#endif
