---
name: log-work
description: Runs project verification checks and appends a structured engineering entry to docs/DEV_LOG.md. Use at the end of every coding session, milestone, or completed phase step.
---
# Verify Work & Update DEV_LOG.md

Execute this checklist before finishing any implementation task:

1. **Run Applicable Verification Commands**
   - Content/Schema changes: `python scripts/validate_content.py`
   - C++ Core changes: build via CMake and run `ctest --output-on-failure`
   - UI changes: run TypeScript typecheck (`npm run typecheck`) and build (`npm run build`)

2. **Append Entry to `docs/DEV_LOG.md`**
   - Never delete or rewrite historical entries.
   - Include: Entry Number & Date, Phase/Step reference, Files Touched, Summary, Key Decisions, Exact Verification Commands + Pass/Fail, and Next Immediate Step.

3. **Report Cleanly to the User**
   - Summarize what passed, what remains, and any decisions needing user sign-off before moving to the next step.
