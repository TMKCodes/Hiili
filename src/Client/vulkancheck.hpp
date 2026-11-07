#pragma once

namespace Tomulo::VulkanCheck {
    // What the game exits with when ensureAvailable() finds no usable Vulkan (the Linux launcher looks for it).
    inline constexpr int NoDriverExitCode = 3;

    // Before the window opens: is there a Vulkan loader, a driver behind it, and a graphics card that can draw to a window
    // (VK_KHR_swapchain)? Returns false when the game cannot start.
    // Windows: says what is missing in a message box and ASKS whether to open the download page of the card's maker (or
    // Windows Update when the card is unknown). Nothing is downloaded or installed by the game itself: the player does that
    // on the page they chose to open.
    // Linux: says it on stderr, and into the file HIILI_VULKAN_REASON_FILE names, if set: the package's launcher
    // (packaging/linux/launcher.sh) shows it in a window with what to install on the player's distribution.
    bool ensureAvailable();
}
