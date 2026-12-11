---
name: add-node
description: Creates a new granular Silicon Mind curriculum node, college-style review primer, parameterized problem template, Systems Lens visualization binding, and graph edges, then validates all JSON schemas. Use when adding new topics, subjects, or exercises to content/.
---
# Add a Granular Curriculum Node

Follow these steps in order whenever authoring new curriculum content:

1. **Check Granularity & Placement**
   - Read `content/graph_edges.json` and verify the target `subject` and `tier` (0-5).
   - Ensure the node covers ONE atomic concept (typically 5-15 minutes of focused study). If the topic is broad, split it into 2-4 granular nodes.

2. **Author the Node JSON**
   - Create `content/subjects/<subject>/nodes/<slug>.json` conforming strictly to `content/schema/node.schema.json`.
   - Include:
     - `prerequisites` (soft recommended foundations—never hard locks).
     - `review_primer` (a 2-4 bullet college-style recap of prior ideas, clickable `linked_review_nodes`, and at least 1 optional quick warmup check).
     - `bridge_edges` (at least 1 cross-subject intersection with an explicit `relation` string).
     - `cpp_reference` (clean, explicit C++20 code + Big-O time/space complexity).
     - `systems_mapping` (exact hardware/memory/OS/CPU mechanism rendered in the right-hand Systems Lens).

3. **Author Parameterized Template(s)**
   - Create one or more files in `content/subjects/<subject>/templates/<template_id>.json` conforming to `content/schema/template.schema.json`.
   - Prefer parameterized ranges (`min`/`max`/choices) over hardcoded static numbers.
   - Bind `systems_lens_binding` to one of the 6 universal visualizers (`memory_stack_grid`, `bit_register_viewer`, `cpu_pipeline_asm`, `big_o_plotter`, `graph_tree_canvas`, `math_vector_plane`) with rich step-by-step visualization metadata.

4. **Wire Into the Complexity Graph**
   - Register the node ID and its prerequisite/bridge edges in `content/graph_edges.json`.

5. **Validate & Log**
   - Run `python scripts/validate_content.py` and fix any schema or dangling-reference errors.
   - Append a short entry to `docs/DEV_LOG.md`.
