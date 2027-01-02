# Triptorelin depot (0.0.5 tracked-only evidence)

## Identity

- Drug/product: Triptorelin depot.
- Direction/class: transfeminine, antiandrogen.
- Route: intramuscular.

## Analyte and model

Tracked-only in 0.0.5. No concentration-time curve, hormone-level effect, or antiandrogen-effect curve is predicted from these dose records. Doses are stored for the user's record and for future evidence-gated modelling; the dose is never clamped to a model ceiling.

## Parameters

No model parameters are defined and no concentration or effect curve is produced by this entry.

## Units, domain, and bounds

- Milligrams (`--mg`) of triptorelin depot dose as recorded. Depot release and effect timing are not modelled in 0.0.5.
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

- Triptorelin population PK/PD; PMID 22691297; DOI not extracted; population PK/PD and testosterone suppression. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
- Pooled triptorelin 1/3/6-month data; PMID 28028737; DOI not extracted; pooled clinical suppression data. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
