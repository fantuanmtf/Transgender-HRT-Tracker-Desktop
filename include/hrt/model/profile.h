#pragma once

#include <cstdint>
#include <string_view>

#include "hrt/base/pgml.h"
#include "hrt/base/result.h"

namespace hrt {

// Direction describes the regimen, not the user's identity.
enum class Direction { feminizing, masculinizing };

inline Result<Direction> parse_direction(std::string_view text) {
    if (text == "feminizing") return Result<Direction>::ok(Direction::feminizing);
    if (text == "masculinizing") return Result<Direction>::ok(Direction::masculinizing);
    return Result<Direction>::err(ErrorCode::invalid_argument, "direction must be feminizing or masculinizing");
}

inline std::string_view to_string(Direction direction) noexcept {
    return direction == Direction::feminizing ? "feminizing" : "masculinizing";
}

enum class Gonadectomy { none, hysterectomy_only, gonadectomy };

inline Result<Gonadectomy> parse_gonadectomy(std::string_view text) {
    if (text == "none") return Result<Gonadectomy>::ok(Gonadectomy::none);
    if (text == "hysterectomy_only") {
        return Result<Gonadectomy>::ok(Gonadectomy::hysterectomy_only);
    }
    if (text == "gonadectomy") return Result<Gonadectomy>::ok(Gonadectomy::gonadectomy);
    return Result<Gonadectomy>::err(
        ErrorCode::invalid_argument,
        "gonadectomy must be none, hysterectomy_only, or gonadectomy");
}

inline std::string_view to_string(Gonadectomy gonadectomy) noexcept {
    switch (gonadectomy) {
        case Gonadectomy::none: return "none";
        case Gonadectomy::hysterectomy_only: return "hysterectomy_only";
        case Gonadectomy::gonadectomy: return "gonadectomy";
    }
    return "none";
}

struct Profile {
    Direction direction{Direction::feminizing};
    std::uint16_t age_years{};
    std::uint32_t height_mm{};
    std::uint32_t weight_g{};
    Gonadectomy gonadectomy{Gonadectomy::none};
    std::int64_t baseline_testosterone_pg_ml{0};
    bool operator==(const Profile&) const = default;
};

inline Status validate_profile(const Profile& profile) {
    if (profile.direction != Direction::feminizing && profile.direction != Direction::masculinizing) {
        return Status::err(ErrorCode::invalid_argument, "invalid direction");
    }
    if (profile.age_years > 130) {
        return Status::err(ErrorCode::out_of_range, "age must be between 0 and 130 years");
    }
    if (profile.height_mm < 500 || profile.height_mm > 2500) {
        return Status::err(ErrorCode::out_of_range, "height must be between 500 and 2500 mm");
    }
    if (profile.weight_g < 10000 || profile.weight_g > 400000) {
        return Status::err(ErrorCode::out_of_range, "weight must be between 10000 and 400000 g");
    }
    if (profile.gonadectomy != Gonadectomy::none &&
        profile.gonadectomy != Gonadectomy::hysterectomy_only &&
        profile.gonadectomy != Gonadectomy::gonadectomy) {
        return Status::err(ErrorCode::invalid_argument, "invalid gonadectomy state");
    }
    if (profile.baseline_testosterone_pg_ml < 0) {
        return Status::err(ErrorCode::invalid_argument,
                           "baseline testosterone must not be negative");
    }
    if (profile.baseline_testosterone_pg_ml >= kPgMlSaturatedHundredths) {
        return Status::err(ErrorCode::out_of_range,
                           "baseline testosterone exceeds the supported range");
    }
    return Status::ok(std::monostate{});
}

}  // namespace hrt
