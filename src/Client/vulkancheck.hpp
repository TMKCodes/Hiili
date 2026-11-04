#pragma once

namespace Tomulo::VulkanCheck {
    // Before the window opens: is there a Vulkan loader (vulkan-1.dll), a driver behind it, and a graphics card that can
    // draw to a window (VK_KHR_swapchain)? If not, says what is missing in a message box and ASKS whether to open the
    // download page of the card's maker (or Windows Update when the card is unknown). Nothing is downloaded or installed
    // by the game itself: the player does that on the page they chose to open. Returns false when the game cannot start.
    // Windows only; elsewhere it returns true.
    bool ensureAvailable();
}
