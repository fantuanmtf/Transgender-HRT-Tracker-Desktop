#include "commands/drugs.h"

#include <algorithm>
#include <string>
#include <vector>

#include "hrt/drugs/catalog.h"

namespace hrt::cli {

int cmd_drugs(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt drugs");
    }
    std::vector<const DrugSpec*> drugs;
    for (const DrugSpec* drug : all_drugs()) drugs.push_back(drug);
    std::sort(drugs.begin(), drugs.end(), [](const DrugSpec* left, const DrugSpec* right) {
        if (left->group != right->group) return left->group < right->group;
        return left->id < right->id;
    });
    for (const Direction group : {Direction::feminizing, Direction::masculinizing}) {
        ctx.out << (group == Direction::feminizing ? "TRANSFEM\n" : "TRANSMASC\n");
        for (const DrugSpec* drug : drugs) {
            if (drug->group != group) continue;
            ctx.out << "  " << drug->id << " | " << drug->class_name << " | "
                    << drug->display_name << " | "
                    << (has_forecast(*drug) ? "forecast" : "tracked-only") << "\n";
        }
    }
    return 0;
}

int cmd_drug_show(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt drug show <drug-id>");
    }
    const std::string& id = args.positionals[0];
    const DrugSpec* drug = find_drug(id);
    if (drug == nullptr) {
        return report_error(ctx, Error{ErrorCode::not_found, "drug not found: " + id});
    }
    ctx.out << "id: " << drug->id << "\n";
    ctx.out << "name: " << drug->display_name << "\n";
    ctx.out << "group: " << to_string(drug->group) << "\n";
    ctx.out << "class: " << drug->class_name << "\n";
    ctx.out << "route: " << to_string(drug->route) << "\n";
    if (drug->analyte.has_value()) {
        ctx.out << "analyte: " << to_string(*drug->analyte) << "\n";
    } else {
        ctx.out << "analyte: none (tracked-only)\n";
    }
    ctx.out << "status: " << (has_forecast(*drug) ? "forecast" : "tracked-only") << "\n";
    if (!has_forecast(*drug) && !drug->tracked_reason.empty()) {
        ctx.out << "tracked-only reason: " << drug->tracked_reason << "\n";
    }
    if (is_gel_dose(*drug)) {
        ctx.out << "dose units: gel grams (exact product concentration: "
                << drug->ug_per_gel_gram << " ug hormone per gram)\n";
    } else {
        ctx.out << "dose units: milligrams (stored as micrograms)\n";
    }
    if (!drug->safety_note.empty()) {
        ctx.out << "safety: " << drug->safety_note << "\n";
    }
    if (drug->hold_minutes != 0) ctx.out << "hold minutes: " << drug->hold_minutes << "\n";
    ctx.out << "covariates: Age is used only by opt-in `forecast --pd` baseline; height and "
               "weight are stored only.\n";
    ctx.out << "evidence: " << drug->evidence_doc << "\n";
    return 0;
}

}  // namespace hrt::cli
