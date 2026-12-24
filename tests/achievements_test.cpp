#include "achievements.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>

namespace {

struct TempDirGuard {
    std::filesystem::path path;
    explicit TempDirGuard(const char* name)
        : path(std::filesystem::temp_directory_path() / name) {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void test_five_horde_and_rescue_triggers() {
    TempDirGuard dir("mall_outbreak_achievements_triggers_test");
    mall::AchievementStore store(dir.path.string());

    assert(store.unlocked_count() == 0);
    assert(!store.active_toast().has_value());

    // 1. First Blood (1 kill)
    auto u1 = store.record_kills(1);
    assert(u1.size() == 1);
    assert(u1[0] == mall::AchievementId::FirstBlood);
    assert(store.is_unlocked(mall::AchievementId::FirstBlood));
    assert(store.active_toast().has_value());
    assert(store.active_toast()->id == mall::AchievementId::FirstBlood);

    // 2. Crowd Breaker (50 kills)
    auto u2 = store.record_kills(48);
    assert(u2.empty());
    assert(store.total_kills() == 49);
    auto u3 = store.record_kills(1);
    assert(u3.size() == 1);
    assert(u3[0] == mall::AchievementId::CrowdBreaker);
    assert(store.is_unlocked(mall::AchievementId::CrowdBreaker));

    // 3. Zombie Genocider (1000 kills)
    auto u4 = store.record_kills(950);
    assert(u4.size() == 1);
    assert(u4[0] == mall::AchievementId::ZombieGenocider);
    assert(store.is_unlocked(mall::AchievementId::ZombieGenocider));
    assert(store.total_kills() == 1000);

    // Duplicate kills must not re-unlock or re-toast
    auto u_dup = store.record_kills(25);
    assert(u_dup.empty());

    // 4. First Rescue (1 rescue)
    auto r1 = store.record_rescues(1, 1);
    assert(r1.size() == 1);
    assert(r1[0] == mall::AchievementId::FirstRescue);
    assert(store.is_unlocked(mall::AchievementId::FirstRescue));

    // 5. Saint of the Mall (all 6 survivors in a run)
    auto r_mid = store.record_rescues(4, 5);
    assert(r_mid.empty());
    auto r_all = store.record_rescues(1, 6);
    assert(r_all.size() == 1);
    assert(r_all[0] == mall::AchievementId::SaintOfTheMall);
    assert(store.is_unlocked(mall::AchievementId::SaintOfTheMall));
    assert(store.unlocked_count() == 5);
}

void test_toast_queue_stepping_and_persistence() {
    TempDirGuard dir("mall_outbreak_achievements_persist_test");

    {
        mall::AchievementStore store(dir.path.string());
        // Unlock FirstBlood + CrowdBreaker in one burst -> 2 queued toasts
        auto unlocked = store.record_kills(50);
        assert(unlocked.size() == 2);
        assert(store.pending_toast_count() == 2);
        assert(store.active_toast()->id == mall::AchievementId::FirstBlood);

        // Advance 3.0s: still showing FirstBlood
        store.step_toast(3.0f);
        assert(store.active_toast()->id == mall::AchievementId::FirstBlood);

        // Advance 1.5s (4.5s total): advances to CrowdBreaker with 3.5s remaining
        store.step_toast(1.5f);
        assert(store.pending_toast_count() == 1);
        assert(store.active_toast()->id == mall::AchievementId::CrowdBreaker);

        // Advance past end: queue empties
        store.step_toast(4.0f);
        assert(!store.active_toast().has_value());
        assert(store.pending_toast_count() == 0);

        // Also record 2 rescues and save
        store.record_rescues(2, 2);
        assert(std::filesystem::exists(store.save_path()));
    }

    // Reload in a fresh store instance
    mall::AchievementStore reloaded(dir.path.string());
    assert(reloaded.load());
    assert(reloaded.total_kills() == 50);
    assert(reloaded.total_rescues() == 2);
    assert(reloaded.best_run_rescues() == 2);
    assert(reloaded.is_unlocked(mall::AchievementId::FirstBlood));
    assert(reloaded.is_unlocked(mall::AchievementId::CrowdBreaker));
    assert(reloaded.is_unlocked(mall::AchievementId::FirstRescue));
    assert(!reloaded.is_unlocked(mall::AchievementId::ZombieGenocider));
    assert(!reloaded.is_unlocked(mall::AchievementId::SaintOfTheMall));
    assert(reloaded.unlocked_count() == 3);
    // Loading persisted unlocks must NOT re-enqueue toast popups
    assert(!reloaded.active_toast().has_value());
}

void test_missing_and_corrupt_json_handling() {
    TempDirGuard dir("mall_outbreak_achievements_corrupt_test");
    mall::AchievementStore missing(dir.path.string());
    assert(!missing.load());
    assert(missing.unlocked_count() == 0);

    {
        std::ofstream bad(missing.save_path(), std::ios::out | std::ios::trunc);
        bad << "{ this is not valid json !!!";
    }
    mall::AchievementStore corrupt(dir.path.string());
    corrupt.load();
    assert(corrupt.unlocked_count() == 0);
    assert(corrupt.total_kills() == 0);
}

} // namespace

int main() {
    test_five_horde_and_rescue_triggers();
    test_toast_queue_stepping_and_persistence();
    test_missing_and_corrupt_json_handling();
    std::cout << "All achievement store tests passed.\n";
    return 0;
}
