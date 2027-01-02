#pragma once

#include <string_view>

#include "hrt/base/result.h"

namespace hrt {

enum class Analyte { estradiol, testosterone, progesterone, prolactin, lh, fsh, shbg, albumin };

inline std::string_view to_string(Analyte analyte) noexcept {
    switch (analyte) {
        case Analyte::estradiol: return "estradiol";
        case Analyte::testosterone: return "testosterone";
        case Analyte::progesterone: return "progesterone";
        case Analyte::prolactin: return "prolactin";
        case Analyte::lh: return "lh";
        case Analyte::fsh: return "fsh";
        case Analyte::shbg: return "shbg";
        case Analyte::albumin: return "albumin";
    }
    return "unknown";
}

inline Result<Analyte> parse_analyte(std::string_view text) {
    if (text == "estradiol") return Result<Analyte>::ok(Analyte::estradiol);
    if (text == "testosterone") return Result<Analyte>::ok(Analyte::testosterone);
    if (text == "progesterone") return Result<Analyte>::ok(Analyte::progesterone);
    if (text == "prolactin") return Result<Analyte>::ok(Analyte::prolactin);
    if (text == "lh") return Result<Analyte>::ok(Analyte::lh);
    if (text == "fsh") return Result<Analyte>::ok(Analyte::fsh);
    if (text == "shbg") return Result<Analyte>::ok(Analyte::shbg);
    if (text == "albumin") return Result<Analyte>::ok(Analyte::albumin);
    return Result<Analyte>::err(ErrorCode::invalid_argument, "unknown analyte");
}

inline bool is_modeled_analyte(Analyte analyte) noexcept {
    return analyte == Analyte::estradiol || analyte == Analyte::testosterone;
}

}  // namespace hrt
