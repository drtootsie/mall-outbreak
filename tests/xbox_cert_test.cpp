#include "xbox_cert.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "CHECK failed at line " << __LINE__ << ": " #cond << "\n";                \
            std::abort();                                                                          \
        }                                                                                          \
    } while (0)

namespace {

void test_tv_safe_zone_margins_and_clamping() {
    const mall::SafeZoneMargins sz = mall::compute_tv_safe_zone(1280, 720, 0.05f);
    CHECK(sz.left == 64);
    CHECK(sz.top == 36);
    CHECK(sz.right == 1216);
    CHECK(sz.bottom == 684);
    CHECK(sz.width() == 1152);
    CHECK(sz.height() == 648);

    // Top HUD & bottom HUD inside 5% safe zone
    CHECK(mall::is_rect_within_safe_zone(sz.left, sz.top, sz.width(), 48, sz));
    CHECK(mall::is_rect_within_safe_zone(sz.left, sz.bottom - 26, sz.width(), 26, sz));

    // Legacy out-of-bounds HUD rects fail safe-zone check
    CHECK(!mall::is_rect_within_safe_zone(40, 8, 1200, 48, sz));
    CHECK(!mall::is_rect_within_safe_zone(40, 686, 1200, 26, sz));

    // Clamping pulls out-of-bounds rects back inside safe zone
    int x = 10;
    int y = 5;
    mall::clamp_rect_to_safe_zone(x, y, 200, 40, sz);
    CHECK(mall::is_rect_within_safe_zone(x, y, 200, 40, sz));

    x = 1200;
    y = 700;
    mall::clamp_rect_to_safe_zone(x, y, 200, 40, sz);
    CHECK(mall::is_rect_within_safe_zone(x, y, 200, 40, sz));
}

void test_controller_disconnect_and_reconnect_flow() {
    // Boot without controller: unplugging/absent does not trigger disconnect prompt
    mall::ControllerCertState pc_state{};
    pc_state.init(false);
    CHECK(!pc_state.on_controller_disconnected(false));
    CHECK(!pc_state.disconnect_prompt_active);

    // Connect a controller, then disconnect while unpaused -> pauses & shows prompt
    CHECK(!pc_state.on_controller_connected());
    CHECK(pc_state.controller_connected);
    CHECK(pc_state.on_controller_disconnected(false));
    CHECK(pc_state.disconnect_prompt_active);
    CHECK(pc_state.disconnect_count == 1);

    // Reconnecting auto-unpauses because it was not paused before disconnect
    CHECK(pc_state.on_controller_connected());
    CHECK(!pc_state.disconnect_prompt_active);

    // Disconnecting while already paused preserves user pause on reconnect
    CHECK(pc_state.on_controller_disconnected(true));
    CHECK(pc_state.disconnect_prompt_active);
    CHECK(!pc_state.on_controller_connected());
    CHECK(!pc_state.disconnect_prompt_active);

    // Keyboard fallback dismisses prompt and respects prior pause state
    CHECK(pc_state.on_controller_disconnected(false));
    CHECK(pc_state.dismiss_with_keyboard());
    CHECK(!pc_state.disconnect_prompt_active);
}

void test_suspend_resume_serialization_and_sanitization() {
    mall::SuspendResumeState orig{};
    orig.elapsed_hours = 23.5f;
    orig.survivor_x = 412.25f;
    orig.survivor_y = 310.75f;
    orig.survivor_hp = 74.5f;
    orig.kills = 482;
    orig.active_wing_index = 3;
    orig.was_paused = true;

    const std::string encoded = mall::serialize_suspend_state(orig);
    mall::SuspendResumeState decoded{};
    CHECK(mall::deserialize_suspend_state(encoded, decoded));
    CHECK(decoded.version == 1);
    CHECK(std::fabs(decoded.elapsed_hours - 23.5f) < 1e-3f);
    CHECK(std::fabs(decoded.survivor_x - 412.25f) < 1e-3f);
    CHECK(std::fabs(decoded.survivor_y - 310.75f) < 1e-3f);
    CHECK(std::fabs(decoded.survivor_hp - 74.5f) < 1e-3f);
    CHECK(decoded.kills == 482);
    CHECK(decoded.active_wing_index == 3);
    CHECK(decoded.was_paused);

    // File round-trip
    const std::string tmp_path = "mall_outbreak_test_suspend.cfg";
    CHECK(mall::save_suspend_state_to_file(tmp_path, orig));
    mall::SuspendResumeState from_file{};
    CHECK(mall::load_suspend_state_from_file(tmp_path, from_file));
    CHECK(from_file.kills == 482);
    std::remove(tmp_path.c_str());

    // Corrupt / empty / out-of-range payloads never crash and sanitize cleanly
    mall::SuspendResumeState bad{};
    CHECK(!mall::deserialize_suspend_state("", bad));
    CHECK(!mall::deserialize_suspend_state("version=99\nkills=10\n", bad));
    CHECK(!mall::deserialize_suspend_state("version=1\nkills=not_a_number\n", bad));

    mall::SuspendResumeState oob{};
    oob.elapsed_hours = 999.0f;
    oob.survivor_x = -500.0f;
    oob.survivor_y = 9999.0f;
    oob.survivor_hp = -10.0f;
    oob.active_wing_index = 42;
    mall::sanitize_suspend_state(oob, 64.0f, 90.0f, 1216.0f, 652.0f, 8);
    CHECK(oob.elapsed_hours == 72.0f);
    CHECK(oob.survivor_x == 64.0f);
    CHECK(oob.survivor_y == 652.0f);
    CHECK(oob.survivor_hp == 1.0f);
    CHECK(oob.active_wing_index == 0);
}

void test_xbox_cert_status_summary() {
    mall::XboxCertStatus status{};
    status.tv_safe_zone_valid = true;
    status.controller_disconnect_handled = true;
    status.suspend_resume_ready = true;
    CHECK(status.all_passed());
}

} // namespace

int main() {
    test_tv_safe_zone_margins_and_clamping();
    test_controller_disconnect_and_reconnect_flow();
    test_suspend_resume_serialization_and_sanitization();
    test_xbox_cert_status_summary();
    std::cout << "All Xbox certification (XR/TCR) tests passed.\n";
    return 0;
}
