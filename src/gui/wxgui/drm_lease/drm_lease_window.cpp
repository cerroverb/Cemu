// The GamePad view on a leased panel (drm_lease_window.h), on dslease (dslease/, MIT).

#include <cstdlib>
#include <cstring>

#include "dslease.h"
#include "wxgui/drm_lease/drm_lease_window.h"
#include "interface/WindowSystem.h"
#include "input/InputManager.h"

namespace Frontend {

namespace {
const char* NonEmpty(const char* value) {
    return value && value[0] ? value : nullptr;
}
} // namespace

DrmLeaseWindow::~DrmLeaseWindow() {
    pump = {};
    dsl_touch_thread_stop(touch);
    dsl_lease_release(lease);
}

bool DrmLeaseWindow::Initialize(const char* connector_name, int wanted_rotation, const char* touch_device) {
    lease = dsl_lease_request(NonEmpty(std::getenv("GAMESCOPE_WAYLAND_DISPLAY")), connector_name);
    if (!lease) {
        return false;
    }
    dsl_kms_target target;
    const int fd = dsl_lease_fd(lease);
    if (dsl_kms_find_target(fd, dsl_lease_connector_id(lease), &target) != 0 ||
        dsl_kms_link_connector(fd, &target) != 0) {
        dsl_lease_release(lease);
        lease = nullptr;
        return false;
    }
    rotation = wanted_rotation >= 0 ? wanted_rotation : target.rotation;
    const bool turned = rotation == 90 || rotation == 270;

    auto& window_info = WindowSystem::GetWindowInfo();
    auto& canvas = window_info.canvas_pad;
    canvas.backend = WindowSystem::WindowHandleInfo::Backend::Drm;
    canvas.drm_lease_fd = fd;
    canvas.drm_connector_id = target.connector_id;
    window_info.pad_width = window_info.phys_pad_width = turned ? target.height : target.width;
    window_info.pad_height = window_info.phys_pad_height = turned ? target.width : target.height;
    window_info.pad_dpi_scale = 1.0;
    window_info.pad_rotation = rotation;

    // the compositor's events (a revoked lease) are read on a thread of their own, the only one using its connection
    pump = std::jthread([this](std::stop_token token) {
        while (!token.stop_requested() && dsl_lease_alive(lease)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
    if (touch_device) {
        touch = dsl_touch_thread_start(std::strcmp(touch_device, "auto") ? touch_device : "bottom_touchscreen", OnTouch,
                                       this);
    }
    cemuLog_log(LogType::Force, "drm-lease: GamePad panel {}x{}, rotation {}", target.width, target.height, rotation);
    return true;
}

// A finger on the panel as the pad canvas's left mouse button, at the canvas pixel the upright picture shows there.
void DrmLeaseWindow::OnTouch(const dsl_touch_point* point, void* data) {
    const auto* window = static_cast<const DrmLeaseWindow*>(data);
    auto& mouse = InputManager::instance().m_pad_mouse;
    std::unique_lock lock(mouse.m_mutex);
    if (!point->down) {
        mouse.left_down = false;
        return;
    }
    float x, y;
    dsl_touch_to_upright(point, window->rotation, &x, &y);
    const auto& window_info = WindowSystem::GetWindowInfo();
    mouse.position = {static_cast<int>(x * window_info.phys_pad_width), static_cast<int>(y * window_info.phys_pad_height)};
    if (!mouse.left_down) {
        mouse.left_down_toggle = true;
    }
    mouse.left_down = true;
}

namespace {
std::unique_ptr<DrmLeaseWindow> drm_lease_window;
bool drm_lease_attempted = false;
} // namespace

DrmLeaseWindow* AcquireDrmLeaseFromEnv() {
    if (drm_lease_attempted) {
        return drm_lease_window.get();
    }
    drm_lease_attempted = true;

    const char* lease_env = std::getenv("CEMU_DRM_LEASE");
    if (lease_env && std::strcmp(lease_env, "0") == 0) {
        return nullptr;
    }
    const char* connector = NonEmpty(std::getenv("CEMU_DRM_LEASE_CONNECTOR"));
    const char* rotation_env = std::getenv("CEMU_DRM_LEASE_ROTATION");
    const char* touch_env = std::getenv("CEMU_DRM_LEASE_TOUCH");
    const char* touch_device = !touch_env ? "auto" : std::strcmp(touch_env, "off") ? NonEmpty(touch_env) : nullptr;

    auto window = std::make_unique<DrmLeaseWindow>();
    if (window->Initialize(connector, rotation_env ? std::atoi(rotation_env) : -1, touch_device)) {
        drm_lease_window = std::move(window);
        cemuLog_log(LogType::Force, "GamePad view routed to DRM lease output");
    } else if (connector) {
        cemuLog_log(LogType::Force, "DRM lease connector '{}' unavailable, using the regular window", connector);
    }
    return drm_lease_window.get();
}

bool DrmLeaseActive() {
    return drm_lease_window != nullptr;
}

} // namespace Frontend
