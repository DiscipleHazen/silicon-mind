---
trigger: always_on
---
# Silicon Mind Core Invariants

Follow these constraints on every task in this repository:

- **Context First:** Always read `docs/ARCHITECTURE.md` and the latest 3 entries of `docs/DEV_LOG.md` before proposing a plan or editing files.
- **Data Contracts Are Source of Truth:** All curriculum files must strictly validate against `content/schema/node.schema.json`, `content/schema/template.schema.json`, and `content/schema/systems_lens.schema.json`. Run `python scripts/validate_content.py` after any content or schema change.
- **Non-Linear Access Model:** Every node across Tiers 0-5 is open to study in any order. Mastery lights up nodes and connecting filaments on the Complexity Map. Never hard-lock nodes behind prerequisites; instead surface `review_primer` warmups when prerequisite mastery is below 70%.
- **FSRS-6 Standard:** Use the 21-parameter FSRS-6 model (`w0..w20`) with default research weights and 90% default target retention. Do not substitute SM-2 or older FSRS-4/5 formulas.
- **No Unverified Claims:** Run unit tests / build commands before marking a step complete. Record exact commands run and outcomes in `docs/DEV_LOG.md`.
- **Keep Diffs Scoped:** Modify only the module requested in the current implementation phase. If an architectural contract needs changing, update `docs/ARCHITECTURE.md` first and flag it clearly.
