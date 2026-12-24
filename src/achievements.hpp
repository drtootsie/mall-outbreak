#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace mall {

enum class AchievementId {
    FirstBlood,
    CrowdBreaker,
    ZombieGenocider,
    FirstRescue,
    SaintOfTheMall,
};

struct AchievementDef {
    AchievementId id;
    const char* key;
    const char* title;
    const char* description;
};

struct AchievementToast {
    AchievementId id;
    std::string key;
    std::string title;
    std::string description;
    float remaining_sec = 0.0f;
    float duration_sec = 4.0f;
};

inline constexpr std::array<AchievementDef, 5> kAchievements = {{
    {
        AchievementId::FirstBlood,
        "first_blood",
        "FIRST BLOOD",
        "SLAY YOUR FIRST ZOMBIE",
    },
    {
        AchievementId::CrowdBreaker,
        "crowd_breaker",
        "CROWD BREAKER",
        "SLAY 50 ZOMBIES",
    },
    {
        AchievementId::ZombieGenocider,
        "zombie_genocider",
        "ZOMBIE GENOCIDER",
        "SLAY 1000 ZOMBIES",
    },
    {
        AchievementId::FirstRescue,
        "first_rescue",
        "FIRST RESCUE",
        "ESCORT 1 SURVIVOR TO SAFETY",
    },
    {
        AchievementId::SaintOfTheMall,
        "saint_of_the_mall",
        "SAINT OF THE MALL",
        "RESCUE ALL 6 SURVIVORS",
    },
}};

inline const AchievementDef& get_achievement_def(AchievementId id) {
    for (const auto& def : kAchievements) {
        if (def.id == id) {
            return def;
        }
    }
    return kAchievements[0];
}

inline std::optional<AchievementId> achievement_id_from_key(std::string_view key) {
    for (const auto& def : kAchievements) {
        if (key == def.key) {
            return def.id;
        }
    }
    return std::nullopt;
}

class AchievementStore {
public:
    static constexpr float kDefaultToastDurationSec = 4.0f;

    explicit AchievementStore(std::string save_dir = "") {
        set_save_directory(std::move(save_dir));
    }

    void set_save_directory(std::string save_dir) {
        save_dir_ = std::move(save_dir);
        if (save_dir_.empty()) {
            save_path_.clear();
        } else {
            save_path_ = std::filesystem::path(save_dir_) / "achievements.json";
        }
    }

    const std::filesystem::path& save_path() const { return save_path_; }

    bool load() {
        if (save_path_.empty()) {
            return false;
        }
        std::error_code ec;
        if (!std::filesystem::exists(save_path_, ec) || ec) {
            return false;
        }
        std::ifstream in(save_path_, std::ios::in | std::ios::binary);
        if (!in.is_open()) {
            return false;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::string content = ss.str();
        if (content.empty()) {
            return false;
        }

        if (const auto kills = parse_uint_field(content, "total_kills")) {
            total_kills_ = *kills;
        }
        if (const auto rescues = parse_uint_field(content, "total_rescues")) {
            total_rescues_ = *rescues;
        }
        if (const auto best_run = parse_uint_field(content, "best_run_rescues")) {
            best_run_rescues_ = *best_run;
        }

        const std::vector<std::string> keys = parse_string_array(content, "unlocked");
        for (const std::string& key : keys) {
            if (const auto id = achievement_id_from_key(key)) {
                unlocked_[index_of(*id)] = true;
            }
        }
        return true;
    }

    bool save() const {
        if (save_path_.empty()) {
            return false;
        }
        std::error_code ec;
        if (save_path_.has_parent_path()) {
            std::filesystem::create_directories(save_path_.parent_path(), ec);
            if (ec) {
                return false;
            }
        }

        const std::string json = to_json();
        std::filesystem::path tmp_path = save_path_;
        tmp_path += ".tmp";

        {
            std::ofstream out(tmp_path, std::ios::out | std::ios::trunc | std::ios::binary);
            if (!out.is_open()) {
                return false;
            }
            out.write(json.data(), static_cast<std::streamsize>(json.size()));
            out.flush();
            if (!out.good()) {
                return false;
            }
        }

        std::filesystem::rename(tmp_path, save_path_, ec);
        if (ec) {
            std::error_code rm_ec;
            std::filesystem::remove(tmp_path, rm_ec);
            std::ofstream direct_out(save_path_, std::ios::out | std::ios::trunc | std::ios::binary);
            if (!direct_out.is_open()) {
                return false;
            }
            direct_out.write(json.data(), static_cast<std::streamsize>(json.size()));
            direct_out.flush();
            return direct_out.good();
        }
        return true;
    }

    std::string to_json() const {
        std::ostringstream out;
        out << "{\n";
        out << "  \"version\": 1,\n";
        out << "  \"total_kills\": " << total_kills_ << ",\n";
        out << "  \"total_rescues\": " << total_rescues_ << ",\n";
        out << "  \"best_run_rescues\": " << best_run_rescues_ << ",\n";
        out << "  \"unlocked\": [";
        bool first = true;
        for (const auto& def : kAchievements) {
            if (!is_unlocked(def.id)) {
                continue;
            }
            if (!first) {
                out << ", ";
            }
            first = false;
            out << "\"" << escape_json(def.key) << "\"";
        }
        out << "]\n";
        out << "}\n";
        return out.str();
    }

    std::vector<AchievementId> record_kills(std::size_t gained_kills) {
        std::vector<AchievementId> newly_unlocked;
        if (gained_kills == 0) {
            return newly_unlocked;
        }
        total_kills_ += gained_kills;

        if (total_kills_ >= 1 && unlock_internal(AchievementId::FirstBlood)) {
            newly_unlocked.push_back(AchievementId::FirstBlood);
        }
        if (total_kills_ >= 50 && unlock_internal(AchievementId::CrowdBreaker)) {
            newly_unlocked.push_back(AchievementId::CrowdBreaker);
        }
        if (total_kills_ >= 1000 && unlock_internal(AchievementId::ZombieGenocider)) {
            newly_unlocked.push_back(AchievementId::ZombieGenocider);
        }

        if (!newly_unlocked.empty()) {
            save();
        }
        return newly_unlocked;
    }

    std::vector<AchievementId> record_rescues(std::size_t gained_rescues, std::size_t current_run_rescued) {
        std::vector<AchievementId> newly_unlocked;
        if (gained_rescues == 0 && current_run_rescued <= best_run_rescues_) {
            return newly_unlocked;
        }
        total_rescues_ += gained_rescues;
        best_run_rescues_ = std::max(best_run_rescues_, current_run_rescued);

        if ((total_rescues_ >= 1 || best_run_rescues_ >= 1) &&
            unlock_internal(AchievementId::FirstRescue)) {
            newly_unlocked.push_back(AchievementId::FirstRescue);
        }
        if (best_run_rescues_ >= 6 && unlock_internal(AchievementId::SaintOfTheMall)) {
            newly_unlocked.push_back(AchievementId::SaintOfTheMall);
        }

        if (!newly_unlocked.empty()) {
            save();
        }
        return newly_unlocked;
    }

    void step_toast(float dt) {
        if (dt <= 0.0f || toast_queue_.empty()) {
            return;
        }
        toast_queue_.front().remaining_sec -= dt;
        while (!toast_queue_.empty() && toast_queue_.front().remaining_sec <= 0.0f) {
            const float overflow = -toast_queue_.front().remaining_sec;
            toast_queue_.pop_front();
            if (!toast_queue_.empty()) {
                toast_queue_.front().remaining_sec -= overflow;
            }
        }
    }

    std::optional<AchievementToast> active_toast() const {
        if (toast_queue_.empty()) {
            return std::nullopt;
        }
        return toast_queue_.front();
    }

    std::size_t pending_toast_count() const { return toast_queue_.size(); }

    bool is_unlocked(AchievementId id) const {
        return unlocked_[index_of(id)];
    }

    std::size_t unlocked_count() const {
        return static_cast<std::size_t>(
            std::count(unlocked_.begin(), unlocked_.end(), true));
    }

    std::size_t total_kills() const { return total_kills_; }
    std::size_t total_rescues() const { return total_rescues_; }
    std::size_t best_run_rescues() const { return best_run_rescues_; }

private:
    static std::size_t index_of(AchievementId id) {
        return static_cast<std::size_t>(id);
    }

    bool unlock_internal(AchievementId id) {
        const std::size_t idx = index_of(id);
        if (unlocked_[idx]) {
            return false;
        }
        unlocked_[idx] = true;
        const AchievementDef& def = get_achievement_def(id);
        toast_queue_.push_back(AchievementToast{
            def.id,
            def.key,
            def.title,
            def.description,
            kDefaultToastDurationSec,
            kDefaultToastDurationSec,
        });
        return true;
    }

    static std::string escape_json(std::string_view input) {
        std::string out;
        out.reserve(input.size());
        for (const char ch : input) {
            if (ch == '"' || ch == '\\') {
                out.push_back('\\');
            }
            out.push_back(ch);
        }
        return out;
    }

    static std::optional<std::size_t> find_field_value_start(std::string_view json, std::string_view key) {
        const std::string needle = "\"" + std::string(key) + "\"";
        std::size_t pos = 0;
        while ((pos = json.find(needle, pos)) != std::string_view::npos) {
            pos += needle.size();
            while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
                ++pos;
            }
            if (pos < json.size() && json[pos] == ':') {
                ++pos;
                while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
                    ++pos;
                }
                return pos;
            }
        }
        return std::nullopt;
    }

    static std::optional<std::size_t> parse_uint_field(std::string_view json, std::string_view key) {
        const auto start = find_field_value_start(json, key);
        if (!start || *start >= json.size()) {
            return std::nullopt;
        }
        std::size_t i = *start;
        if (!std::isdigit(static_cast<unsigned char>(json[i]))) {
            return std::nullopt;
        }
        std::size_t val = 0;
        while (i < json.size() && std::isdigit(static_cast<unsigned char>(json[i]))) {
            val = val * 10 + static_cast<std::size_t>(json[i] - '0');
            ++i;
        }
        return val;
    }

    static std::vector<std::string> parse_string_array(std::string_view json, std::string_view key) {
        std::vector<std::string> result;
        const auto start = find_field_value_start(json, key);
        if (!start || *start >= json.size() || json[*start] != '[') {
            return result;
        }
        std::size_t i = *start + 1;
        while (i < json.size()) {
            while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) {
                ++i;
            }
            if (i >= json.size() || json[i] == ']') {
                break;
            }
            if (json[i] == ',') {
                ++i;
                continue;
            }
            if (json[i] != '"') {
                ++i;
                continue;
            }
            ++i;
            std::string item;
            while (i < json.size() && json[i] != '"') {
                if (json[i] == '\\' && (i + 1) < json.size()) {
                    ++i;
                }
                item.push_back(json[i]);
                ++i;
            }
            if (i < json.size() && json[i] == '"') {
                ++i;
            }
            result.push_back(std::move(item));
        }
        return result;
    }

    std::string save_dir_;
    std::filesystem::path save_path_;
    std::array<bool, kAchievements.size()> unlocked_{};
    std::size_t total_kills_ = 0;
    std::size_t total_rescues_ = 0;
    std::size_t best_run_rescues_ = 0;
    std::deque<AchievementToast> toast_queue_;
};

} // namespace mall
