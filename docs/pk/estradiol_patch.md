# Estradiol transdermal patch (0.0.5 tracked-only evidence)

## Identity

- Drug/product: Estradiol transdermal patch.
- Direction/class: transfeminine, estrogen.
- Route: transdermal.

## Analyte and model

Tracked-only in 0.0.5. No concentration-time curve, hormone-level effect, or antiandrogen-effect curve is predicted from these dose records. Doses are stored for the user's record and for future evidence-gated modelling; the dose is never clamped to a model ceiling.

## Parameters

No model parameters are defined and no concentration or effect curve is produced by this entry.

## Units, domain, and bounds

- Milligrams (`--mg`) as recorded by the user; product patch strength is entered as the hormone amount. No patch-release model is implemented.
- Doses are stored as integer micrograms; there is no per-drug model ceiling.

## Assumptions and limitations

- The evidence is insufficient for a defensible release concentration forecast or hormone-effect forecast for this formulation. No placeholder parameters or curves are used.
- Formulations, strengths, application sites, and generic products can differ; do not transfer a model from another product.
- See the shared PK/PD documentation for future evidence-gated modelling.

## Validation

Not applicable; no concentration or effect model is defined for this tracked-only entry.

## Covariates

None applied; no model is defined.

## Safety

Use only as prescribed and discuss adverse effects, interactions, and monitoring with a clinician. This app is not medical advice and does not recommend dose changes.

## References

- Scoping review of injectable estradiol in transgender care; PMID 38782202; DOI not extracted; route comparison context; not a patch PK model. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
- Transgender youth estradiol routes; PMID 38029927; DOI not extracted; route-use context; not a patch PK model. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
