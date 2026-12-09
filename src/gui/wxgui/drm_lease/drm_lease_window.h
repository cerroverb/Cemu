// The GamePad view on a panel the compositor leases (drm-lease-v1, the AYN Thor's bottom panel in gamescope), on dslease
// (dslease/, MIT): the lease, the connector linked to its CRTC for VK_KHR_display, the panel's orientation and the
// panel's evdev touchscreen. The Vulkan renderer presents to it through VK_KHR_display (CreateDrmDisplaySurface).

#pragma once

#include <memory>
#include <thread>

struct dsl_lease;
struct dsl_touch_thread;
struct dsl_touch_point;

namespace Frontend {

class DrmLeaseWindow {
public:
    DrmLeaseWindow() = default;
    ~DrmLeaseWindow();

    /// Leases the connector (nullptr: the first one offered), links it to its CRTC and fills the pad's WindowSystem
    /// info. rotation is the picture's turn in degrees counter-clockwise, or -1 for the panel's orientation.
    /// touch_device names the evdev touchscreen ("auto": bottom_touchscreen), nullptr reads no touch.
    bool Initialize(const char* connector_name, int rotation, const char* touch_device);

private:
    static void OnTouch(const dsl_touch_point* point, void* data);

    dsl_lease* lease = nullptr;
    dsl_touch_thread* touch = nullptr;
    std::jthread pump;
    int rotation = 0;
};

/// Reads the CEMU_DRM_LEASE* environment, leases the connector once and keeps it for the lifetime of the process.
/// Returns nullptr when disabled or unavailable.
DrmLeaseWindow* AcquireDrmLeaseFromEnv();

bool DrmLeaseActive();

} // namespace Frontend
