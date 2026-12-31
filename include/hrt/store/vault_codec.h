#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "hrt/base/result.h"
#include "hrt/store/json_parser.h"
#include "hrt/store/json_value.h"
#include "hrt/store/json_writer.h"
#include "hrt/store/vault.h"

namespace hrt::vault_detail {

inline const JsonValue* field(const JsonValue::Object& object, std::string_view key) {
    for (const auto& entry : object) {
        if (entry.first == key) return &entry.second;
    }
    return nullptr;
}

inline bool read_integer(const JsonValue::Object& object, std::string_view key, std::int64_t& out) {
    const JsonValue* value = field(object, key);
    if (value == nullptr || !std::holds_alternative<std::int64_t>(value->data)) return false;
    out = std::get<std::int64_t>(value->data);
    return true;
}

inline Result<Vault> corrupt(std::string message) {
    return Result<Vault>::err(ErrorCode::corrupt_data, std::move(message));
}

}  // namespace hrt::vault_detail

namespace hrt {

inline Result<Vault> decode_vault(std::string_view json) {
    const auto parsed = parse_json(json);
    if (!parsed.ok()) {
        return Result<Vault>::err(ErrorCode::corrupt_data,
                                  "invalid vault JSON: " + parsed.error().message);
    }
    const JsonValue& root = parsed.value();
    if (!std::holds_alternative<JsonValue::Object>(root.data)) {
        return vault_detail::corrupt("vault root must be an object");
    }
    const auto& root_object = std::get<JsonValue::Object>(root.data);
    const JsonValue* schema_value = vault_detail::field(root_object, "schema");
    if (!schema_value || !std::holds_alternative<std::int64_t>(schema_value->data)) {
        return vault_detail::corrupt("vault schema must be an integer");
    }
    const std::int64_t schema = std::get<std::int64_t>(schema_value->data);
    if (schema == 1) {
        if (root_object.size() != 3 || vault_detail::field(root_object, "profile") == nullptr ||
            vault_detail::field(root_object, "doses") == nullptr) {
            return vault_detail::corrupt("schema 1 vault must contain only schema, profile, and doses");
        }
    } else if (schema == 2) {
        if (root_object.size() != 4 || vault_detail::field(root_object, "profile") == nullptr ||
            vault_detail::field(root_object, "doses") == nullptr ||
            vault_detail::field(root_object, "labs") == nullptr) {
            return vault_detail::corrupt("schema 2 vault must contain only schema, profile, doses, and labs");
        }
    } else if (schema == 3 || schema == 4) {
        if (root_object.size() != 5 || vault_detail::field(root_object, "profile") == nullptr ||
            vault_detail::field(root_object, "doses") == nullptr ||
            vault_detail::field(root_object, "labs") == nullptr ||
            vault_detail::field(root_object, "journal") == nullptr) {
            return vault_detail::corrupt(
                schema == 3
                    ? "schema 3 vault must contain only schema, profile, doses, labs, and journal"
                    : "schema 4 vault must contain only schema, profile, doses, labs, and journal");
        }
    } else {
        return vault_detail::corrupt("unsupported vault schema");
    }

    const JsonValue* profile_value = vault_detail::field(root_object, "profile");
    if (!profile_value || !std::holds_alternative<JsonValue::Object>(profile_value->data)) {
        return vault_detail::corrupt("profile must be an object");
    }
    const auto& profile_object = std::get<JsonValue::Object>(profile_value->data);
    const bool profile_valid_old = profile_object.size() == 4 &&
        vault_detail::field(profile_object, "direction") != nullptr &&
        vault_detail::field(profile_object, "age_years") != nullptr &&
        vault_detail::field(profile_object, "height_mm") != nullptr &&
        vault_detail::field(profile_object, "weight_g") != nullptr;
    const bool profile_valid_new = schema == 4 && profile_object.size() == 6 &&
        vault_detail::field(profile_object, "direction") != nullptr &&
        vault_detail::field(profile_object, "age_years") != nullptr &&
        vault_detail::field(profile_object, "height_mm") != nullptr &&
        vault_detail::field(profile_object, "weight_g") != nullptr &&
        vault_detail::field(profile_object, "gonadectomy") != nullptr &&
        vault_detail::field(profile_object, "baseline_testosterone_pg_ml") != nullptr;
    if (!profile_valid_old && !profile_valid_new) {
        return vault_detail::corrupt(
            schema == 4
                ? "schema 4 profile must contain only direction, age_years, height_mm, weight_g, gonadectomy, baseline_testosterone_pg_ml"
                : "profile must contain only direction, age_years, height_mm, weight_g");
    }
    const JsonValue* direction_value = vault_detail::field(profile_object, "direction");
    if (!direction_value || !std::holds_alternative<std::string>(direction_value->data)) {
        return vault_detail::corrupt("profile direction must be a string");
    }
    const auto direction = parse_direction(std::get<std::string>(direction_value->data));
    if (!direction.ok()) {
        return Result<Vault>::err(direction.error().code, direction.error().message);
    }
    std::int64_t age = 0;
    std::int64_t height = 0;
    std::int64_t weight = 0;
    if (!vault_detail::read_integer(profile_object, "age_years", age) ||
        !vault_detail::read_integer(profile_object, "height_mm", height) ||
        !vault_detail::read_integer(profile_object, "weight_g", weight)) {
        return vault_detail::corrupt("profile measurements must be integers");
    }
    if (age < 0 || height < 0 || weight < 0) {
        return Result<Vault>::err(ErrorCode::out_of_range, "profile measurements must not be negative");
    }
    if (age > std::numeric_limits<std::uint16_t>::max() ||
        height > std::numeric_limits<std::uint32_t>::max() ||
        weight > std::numeric_limits<std::uint32_t>::max()) {
        return Result<Vault>::err(ErrorCode::out_of_range, "profile measurement is out of range");
    }
    Gonadectomy gonadectomy = Gonadectomy::none;
    std::int64_t baseline_testosterone = 0;
    if (schema == 4) {
        const JsonValue* gonadectomy_value = vault_detail::field(profile_object, "gonadectomy");
        if (!gonadectomy_value || !std::holds_alternative<std::string>(gonadectomy_value->data)) {
            return vault_detail::corrupt("profile gonadectomy must be a string");
        }
        const auto parsed_gonadectomy =
            parse_gonadectomy(std::get<std::string>(gonadectomy_value->data));
        if (!parsed_gonadectomy.ok()) {
            return Result<Vault>::err(parsed_gonadectomy.error().code,
                                      parsed_gonadectomy.error().message);
        }
        gonadectomy = parsed_gonadectomy.value();
        if (!vault_detail::read_integer(profile_object, "baseline_testosterone_pg_ml",
                                        baseline_testosterone)) {
            return vault_detail::corrupt("profile baseline_testosterone_pg_ml must be an integer");
        }
    }
    Vault vault{};
    vault.profile = Profile{direction.value(), static_cast<std::uint16_t>(age),
                            static_cast<std::uint32_t>(height),
                            static_cast<std::uint32_t>(weight),
                            gonadectomy, baseline_testosterone};
    const Status profile_status = validate_profile(vault.profile);
    if (!profile_status.ok()) {
        return Result<Vault>::err(profile_status.error().code, profile_status.error().message);
    }

    const JsonValue* doses_value = vault_detail::field(root_object, "doses");
    if (!doses_value || !std::holds_alternative<JsonValue::Array>(doses_value->data)) {
        return vault_detail::corrupt("doses must be an array");
    }
    const auto& doses_array = std::get<JsonValue::Array>(doses_value->data);
    for (const JsonValue& dose_value : doses_array) {
        if (!std::holds_alternative<JsonValue::Object>(dose_value.data)) {
            return vault_detail::corrupt("dose must be an object");
        }
        const auto& object = std::get<JsonValue::Object>(dose_value.data);
        if (object.size() != 4 || vault_detail::field(object, "id") == nullptr ||
            vault_detail::field(object, "drug") == nullptr ||
            vault_detail::field(object, "dose_ug") == nullptr ||
            vault_detail::field(object, "at") == nullptr) {
            return vault_detail::corrupt("dose must contain only id, drug, dose_ug, at");
        }
        std::int64_t id = 0;
        std::int64_t dose_ug = 0;
        std::int64_t at = 0;
        if (!vault_detail::read_integer(object, "id", id) ||
            !vault_detail::read_integer(object, "dose_ug", dose_ug) ||
            !vault_detail::read_integer(object, "at", at)) {
            return vault_detail::corrupt("dose id, dose_ug, and at must be integers");
        }
        const JsonValue* drug_value = vault_detail::field(object, "drug");
        if (!drug_value || !std::holds_alternative<std::string>(drug_value->data)) {
            return vault_detail::corrupt("dose drug must be a string");
        }
        if (id < 1) {
            return Result<Vault>::err(ErrorCode::invalid_argument, "dose id must be at least 1");
        }
        const std::uint64_t dose_id = static_cast<std::uint64_t>(id);
        for (const auto& existing : vault.doses) {
            if (existing.id == dose_id) {
                return Result<Vault>::err(ErrorCode::invalid_argument, "duplicate dose id");
            }
        }
        DoseEvent event{dose_id, std::get<std::string>(drug_value->data), dose_ug, Instant{at}};
        const Status event_status = validate_dose_event(event);
        if (!event_status.ok()) {
            return Result<Vault>::err(event_status.error().code, event_status.error().message);
        }
        vault.doses.push_back(std::move(event));
    }

    if (schema >= 2) {
        const JsonValue* labs_value = vault_detail::field(root_object, "labs");
        if (!labs_value || !std::holds_alternative<JsonValue::Array>(labs_value->data)) {
            return vault_detail::corrupt("labs must be an array");
        }
        const auto& labs_array = std::get<JsonValue::Array>(labs_value->data);
        for (const JsonValue& lab_value : labs_array) {
            if (!std::holds_alternative<JsonValue::Object>(lab_value.data)) {
                return vault_detail::corrupt("lab must be an object");
            }
            const auto& object = std::get<JsonValue::Object>(lab_value.data);
            if (object.size() != 5 || vault_detail::field(object, "id") == nullptr ||
                vault_detail::field(object, "analyte") == nullptr ||
                vault_detail::field(object, "value_hundredths") == nullptr ||
                vault_detail::field(object, "unit") == nullptr ||
                vault_detail::field(object, "at") == nullptr) {
                return vault_detail::corrupt(
                    "lab must contain only id, analyte, value_hundredths, unit, at");
            }
            std::int64_t id = 0;
            std::int64_t value_hundredths = 0;
            std::int64_t at = 0;
            if (!vault_detail::read_integer(object, "id", id) ||
                !vault_detail::read_integer(object, "value_hundredths", value_hundredths) ||
                !vault_detail::read_integer(object, "at", at)) {
                return vault_detail::corrupt("lab id, value_hundredths, and at must be integers");
            }
            const JsonValue* analyte_value = vault_detail::field(object, "analyte");
            const JsonValue* unit_value = vault_detail::field(object, "unit");
            if (!analyte_value || !std::holds_alternative<std::string>(analyte_value->data) ||
                !unit_value || !std::holds_alternative<std::string>(unit_value->data)) {
                return vault_detail::corrupt("lab analyte and unit must be strings");
            }
            if (id < 1) {
                return Result<Vault>::err(ErrorCode::invalid_argument, "lab id must be at least 1");
            }
            const std::uint64_t lab_id = static_cast<std::uint64_t>(id);
            for (const auto& existing : vault.labs) {
                if (existing.id == lab_id) {
                    return Result<Vault>::err(ErrorCode::invalid_argument, "duplicate lab id");
                }
            }
            const auto analyte = parse_analyte(std::get<std::string>(analyte_value->data));
            if (!analyte.ok()) {
                return Result<Vault>::err(analyte.error().code, analyte.error().message);
            }
            if (schema < 4 &&
                (analyte.value() == Analyte::shbg || analyte.value() == Analyte::albumin)) {
                return vault_detail::corrupt(
                    "shbg and albumin labs require vault schema 4");
            }
            LabResult lab{lab_id, analyte.value(), value_hundredths,
                          std::get<std::string>(unit_value->data), Instant{at}};
            const Status lab_status = validate_lab_result(lab);
            if (!lab_status.ok()) {
                return Result<Vault>::err(lab_status.error().code, lab_status.error().message);
            }
            vault.labs.push_back(std::move(lab));
        }
    }

    if (schema >= 3) {
        const JsonValue* journal_value = vault_detail::field(root_object, "journal");
        if (!journal_value || !std::holds_alternative<JsonValue::Array>(journal_value->data)) {
            return vault_detail::corrupt("journal must be an array");
        }
        const auto& journal_array = std::get<JsonValue::Array>(journal_value->data);
        for (const JsonValue& entry_value : journal_array) {
            if (!std::holds_alternative<JsonValue::Object>(entry_value.data)) {
                return vault_detail::corrupt("journal entry must be an object");
            }
            const auto& object = std::get<JsonValue::Object>(entry_value.data);
            if (object.size() != 3 || vault_detail::field(object, "id") == nullptr ||
                vault_detail::field(object, "at") == nullptr ||
                vault_detail::field(object, "text") == nullptr) {
                return vault_detail::corrupt("journal entry must contain only id, at, text");
            }
            std::int64_t id = 0;
            std::int64_t at = 0;
            if (!vault_detail::read_integer(object, "id", id) ||
                !vault_detail::read_integer(object, "at", at)) {
                return vault_detail::corrupt("journal id and at must be integers");
            }
            const JsonValue* text_value = vault_detail::field(object, "text");
            if (!text_value || !std::holds_alternative<std::string>(text_value->data)) {
                return vault_detail::corrupt("journal text must be a string");
            }
            if (id < 1) {
                return Result<Vault>::err(ErrorCode::invalid_argument,
                                          "journal id must be at least 1");
            }
            const std::uint64_t entry_id = static_cast<std::uint64_t>(id);
            for (const auto& existing : vault.journal) {
                if (existing.id == entry_id) {
                    return Result<Vault>::err(ErrorCode::invalid_argument,
                                              "duplicate journal id");
                }
            }
            JournalEntry entry{entry_id, Instant{at}, std::get<std::string>(text_value->data)};
            const Status entry_status = validate_journal_entry(entry);
            if (!entry_status.ok()) {
                return Result<Vault>::err(entry_status.error().code, entry_status.error().message);
            }
            vault.journal.push_back(std::move(entry));
        }
    }
    return Result<Vault>::ok(std::move(vault));
}

inline Result<std::string> encode_vault(const Vault& vault) {
    const Status profile_status = validate_profile(vault.profile);
    if (!profile_status.ok()) {
        return Result<std::string>::err(profile_status.error().code, profile_status.error().message);
    }
    JsonValue::Array doses;
    for (std::size_t i = 0; i < vault.doses.size(); ++i) {
        const DoseEvent& dose = vault.doses[i];
        const Status event_status = validate_dose_event(dose);
        if (!event_status.ok()) {
            return Result<std::string>::err(event_status.error().code, event_status.error().message);
        }
        if (dose.id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return Result<std::string>::err(ErrorCode::out_of_range, "dose id exceeds JSON integer range");
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (vault.doses[j].id == dose.id) {
                return Result<std::string>::err(ErrorCode::invalid_argument, "duplicate dose id");
            }
        }
        JsonValue::Object object;
        object.emplace_back("id", JsonValue(static_cast<std::int64_t>(dose.id)));
        object.emplace_back("drug", JsonValue(dose.drug_id));
        object.emplace_back("dose_ug", JsonValue(dose.dose_ug));
        object.emplace_back("at", JsonValue(dose.at.seconds));
        doses.emplace_back(std::move(object));
    }
    JsonValue::Array labs;
    for (std::size_t i = 0; i < vault.labs.size(); ++i) {
        const LabResult& lab = vault.labs[i];
        const Status lab_status = validate_lab_result(lab);
        if (!lab_status.ok()) {
            return Result<std::string>::err(lab_status.error().code, lab_status.error().message);
        }
        if (lab.id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return Result<std::string>::err(ErrorCode::out_of_range, "lab id exceeds JSON integer range");
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (vault.labs[j].id == lab.id) {
                return Result<std::string>::err(ErrorCode::invalid_argument, "duplicate lab id");
            }
        }
        JsonValue::Object object;
        object.emplace_back("id", JsonValue(static_cast<std::int64_t>(lab.id)));
        object.emplace_back("analyte", JsonValue(std::string(to_string(lab.analyte))));
        object.emplace_back("value_hundredths", JsonValue(lab.value_hundredths));
        object.emplace_back("unit", JsonValue(lab.unit));
        object.emplace_back("at", JsonValue(lab.at.seconds));
        labs.emplace_back(std::move(object));
    }
    JsonValue::Array journal;
    for (std::size_t i = 0; i < vault.journal.size(); ++i) {
        const JournalEntry& entry = vault.journal[i];
        const Status entry_status = validate_journal_entry(entry);
        if (!entry_status.ok()) {
            return Result<std::string>::err(entry_status.error().code, entry_status.error().message);
        }
        if (entry.id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return Result<std::string>::err(ErrorCode::out_of_range,
                                            "journal id exceeds JSON integer range");
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (vault.journal[j].id == entry.id) {
                return Result<std::string>::err(ErrorCode::invalid_argument,
                                                "duplicate journal id");
            }
        }
        JsonValue::Object object;
        object.emplace_back("id", JsonValue(static_cast<std::int64_t>(entry.id)));
        object.emplace_back("at", JsonValue(entry.at.seconds));
        object.emplace_back("text", JsonValue(entry.text));
        journal.emplace_back(std::move(object));
    }
    JsonValue::Object profile_object;
    profile_object.emplace_back("direction", JsonValue(std::string(to_string(vault.profile.direction))));
    profile_object.emplace_back("age_years", JsonValue(static_cast<std::int64_t>(vault.profile.age_years)));
    profile_object.emplace_back("height_mm", JsonValue(static_cast<std::int64_t>(vault.profile.height_mm)));
    profile_object.emplace_back("weight_g", JsonValue(static_cast<std::int64_t>(vault.profile.weight_g)));
    profile_object.emplace_back("gonadectomy",
                                JsonValue(std::string(to_string(vault.profile.gonadectomy))));
    profile_object.emplace_back("baseline_testosterone_pg_ml",
                                JsonValue(vault.profile.baseline_testosterone_pg_ml));
    JsonValue::Object root;
    root.emplace_back("schema", JsonValue(kVaultSchema));
    root.emplace_back("profile", JsonValue(std::move(profile_object)));
    root.emplace_back("doses", JsonValue(std::move(doses)));
    root.emplace_back("labs", JsonValue(std::move(labs)));
    root.emplace_back("journal", JsonValue(std::move(journal)));
    return write_json(JsonValue(std::move(root)));
}

}  // namespace hrt
