# Estradiol gel 0.06% (product-specific) (0.0.5 tracked-only evidence)

## Identity

- Drug/product: Estradiol gel 0.06% (product-specific).
- Direction/class: transfeminine, estrogen.
- Route: transdermal.

## Analyte and model

Tracked-only in 0.0.5. No concentration-time curve, hormone-level effect, or antiandrogen-effect curve is predicted from these dose records. Doses are stored for the user's record and for future evidence-gated modelling; the dose is never clamped to a model ceiling.

## Parameters

No model parameters are defined and no concentration or effect curve is produced by this entry.

## Units, domain, and bounds

- Dose must be entered as measured grams of gel (`--gel-grams`, up to 3 decimals). 0.06% w/w = 600 µg estradiol per gram of gel. Exact examples: 1.25 g = 750 µg = 0.75 mg; 2.5 g = 1500 µg = 1.5 mg. A 25 g tube is package size, not a dose; the CLI has no package-size option.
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

- Archer et al.; PMID 14627859; DOI 10.1097/01.GME.0000070526.74726.8A; product-use evidence for 0.06% gel; 1.25 g and 2.5 g daily application. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
- Brennan et al.; PMID 11294513; DOI 10.1097/00007691-200104000-00007; steady-state estradiol after 0.625/1.25/2.5 g gel. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
- Walters et al.; PMID 9651909; DOI 10.1016/S0378-5122(98)00009-7; 0.06% vs 0.1% gel application area comparison. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
- Taechakraichana et al.; PMID 10087717; DOI not extracted; 2.5 g/day gel use. Access date: 2026-12-31; integrity: none_found (no PubMed notices).
