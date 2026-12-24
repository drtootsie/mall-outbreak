#include "audio_sfx.hpp"
#include "game_feel.hpp"
#include "menus.hpp"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <vector>

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n",               \
                         __FILE__, __LINE__, #cond);                         \
            std::abort();                                                    \
        }                                                                    \
    } while (0)

namespace {

void test_audio_synthesis_and_mixing() {
    mall::AudioEngine audio;
    for (std::size_t i = 0; i < static_cast<std::size_t>(mall::SfxId::Count); ++i) {
        const auto id = static_cast<mall::SfxId>(i);
        const auto& bank = audio.bank(id);
        CHECK(!bank.empty());
        for (float s : bank) {
            CHECK(s >= -1.0f && s <= 1.0f);
        }
    }

    audio.settings().master_volume = 1.0f;
    audio.settings().sfx_volume = 1.0f;
    audio.settings().muted = false;

    audio.play(mall::SfxId::Alarm, 1.0f);
    audio.play(mall::SfxId::Craft, 1.0f);
    CHECK(audio.active_voice_count() == 2);

    std::vector<float> buf(512, 0.0f);
    audio.mix_samples(buf.data(), static_cast<int>(buf.size()));
    float peak = 0.0f;
    for (float s : buf) {
        CHECK(s >= -1.0f && s <= 1.0f);
        peak = std::max(peak, std::fabs(s));
    }
    CHECK(peak > 0.01f);

    audio.settings().muted = true;
    audio.play(mall::SfxId::Swing, 1.0f);
    CHECK(audio.settings().effective_gain() == 0.0f);
}

void test_deadzone_rumble_shake_and_safezone() {
    float ox = 1.0f, oy = 1.0f;
    mall::apply_radial_deadzone(2000, -2000, 0.20f, ox, oy);
    CHECK(ox == 0.0f && oy == 0.0f);

    mall::apply_radial_deadzone(32767, 0, 0.20f, ox, oy);
    CHECK(std::fabs(ox - 1.0f) < 1e-3f);
    CHECK(std::fabs(oy) < 1e-5f);

    mall::ControllerSettings pad;
    pad.left_deadzone = 0.99f;
    pad.right_deadzone = 0.00f;
    pad.rumble_strength = 2.0f;
    pad.clamp();
    CHECK(std::fabs(pad.left_deadzone - 0.45f) < 1e-5f);
    CHECK(std::fabs(pad.right_deadzone - 0.05f) < 1e-5f);
    CHECK(std::fabs(pad.rumble_strength - 1.0f) < 1e-5f);

    mall::RumbleManager rumble;
    pad.rumble_enabled = false;
    CHECK(!rumble.trigger(nullptr, pad, mall::RumblePreset::HeavyCraft));

    mall::ScreenShake shake;
    shake.add_trauma(0.5f);
    CHECK(shake.trauma() > 0.4f);
    shake.step(0.1f);
    int sx = 0, sy = 0;
    shake.current_offset(sx, sy);
    CHECK(sx != 0 || sy != 0);
    shake.step(1.0f);
    CHECK(shake.trauma() == 0.0f);

    mall::HudSafeZone sz;
    sz.margin_pct = 0.05f;
    const mall::SafeRect r = sz.rect();
    CHECK(r.x == 64 && r.y == 36);
    CHECK(r.w == 1152 && r.h == 648);
    sz.margin_pct = 0.50f;
    sz.clamp();
    CHECK(std::fabs(sz.margin_pct - 0.10f) < 1e-5f);
}

void test_title_pause_settings_and_radial_menu() {
    mall::MenuSystem menu;
    mall::AudioSettings audio;
    mall::ControllerSettings pad;
    mall::HudSafeZone safe_zone;
    mall::MenuFeedback fb{};

    CHECK(menu.screen() == mall::GameScreen::Title);
    menu.step_title(mall::MenuInput{false, true, false, false, false, false}, audio, pad, safe_zone, fb);
    CHECK(fb.moved && menu.title_cursor() == 1);
    const auto open_act = menu.step_title(
        mall::MenuInput{false, false, false, false, true, false}, audio, pad, safe_zone, fb);
    CHECK(open_act == mall::TitleAction::OpenSettings);
    CHECK(menu.subpage() == mall::MenuSubPage::Settings);

    const float prev_vol = audio.sfx_volume;
    menu.step_title(mall::MenuInput{false, false, true, false, false, false}, audio, pad, safe_zone, fb);
    CHECK(audio.sfx_volume < prev_vol);

    menu.step_title(mall::MenuInput{false, false, false, false, false, true}, audio, pad, safe_zone, fb);
    CHECK(menu.subpage() == mall::MenuSubPage::Main);
    menu.step_title(mall::MenuInput{true, false, false, false, false, false}, audio, pad, safe_zone, fb);
    const auto start_act = menu.step_title(
        mall::MenuInput{false, false, false, false, true, false}, audio, pad, safe_zone, fb);
    CHECK(start_act == mall::TitleAction::StartGame);
    CHECK(menu.screen() == mall::GameScreen::Playing);

    menu.open_pause();
    CHECK(menu.screen() == mall::GameScreen::Paused);
    menu.step_pause(mall::MenuInput{false, true, false, false, false, false}, audio, pad, safe_zone, fb);
    menu.step_pause(mall::MenuInput{false, true, false, false, false, false}, audio, pad, safe_zone, fb);
    const auto restart_act = menu.step_pause(
        mall::MenuInput{false, false, false, false, true, false}, audio, pad, safe_zone, fb);
    CHECK(restart_act == mall::PauseAction::RestartRun);
    CHECK(menu.screen() == mall::GameScreen::Playing);

    mall::WeaponInventory weapons;
    weapons.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::BaseballBat));
    weapons.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::Chainsaw));
    mall::FoodInventory foods;
    foods.add_food(mall::FoodId::ApplePie);

    mall::RadialMenu radial;
    radial.open(weapons, foods);
    CHECK(radial.is_open());
    CHECK(radial.sector(0).occupied && !radial.sector(0).is_food);
    CHECK(radial.sector(1).occupied && !radial.sector(1).is_food);
    CHECK(radial.sector(4).occupied && radial.sector(4).is_food);

    CHECK(radial.update_stick(0.0f, 1.0f));
    CHECK(radial.selected_sector() == 4);
    CHECK(radial.active_sector().is_food);
    CHECK(foods.select_slot(radial.active_sector().source_index));

    CHECK(radial.update_stick(0.75f, -0.75f));
    CHECK(radial.selected_sector() == 1);
    CHECK(weapons.select_slot(radial.active_sector().source_index));
    CHECK(weapons.equipped().id == mall::WeaponId::Chainsaw);
}

} // namespace

int main() {
    test_audio_synthesis_and_mixing();
    test_deadzone_rumble_shake_and_safezone();
    test_title_pause_settings_and_radial_menu();
    return 0;
}
