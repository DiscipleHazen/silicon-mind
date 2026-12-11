#!/usr/bin/env python3
"""Validate all Silicon Mind curriculum nodes, problem templates, Systems Lens snapshots, and graph edges."""

import json
import sys
from pathlib import Path

try:
    import jsonschema
    HAS_JSONSCHEMA = True
except ImportError:
    HAS_JSONSCHEMA = False

ROOT = Path(__file__).resolve().parent.parent
SCHEMA_DIR = ROOT / "content" / "schema"
CONTENT_DIR = ROOT / "content"


def load_json(path: Path):
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def validate_against_schema(data, schema, label: str, errors: list[str]):
    if HAS_JSONSCHEMA:
        validator = jsonschema.Draft202012Validator(schema)
        for err in validator.iter_errors(data):
            loc = ".".join(str(p) for p in err.absolute_path) or "<root>"
            errors.append(f"[{label}] {loc}: {err.message}")
    else:
        for req in schema.get("required", []):
            if req not in data:
                errors.append(f"[{label}] missing required field '{req}'")


def main() -> int:
    errors: list[str] = []

    node_schema = load_json(SCHEMA_DIR / "node.schema.json")
    template_schema = load_json(SCHEMA_DIR / "template.schema.json")
    lens_schema = load_json(SCHEMA_DIR / "systems_lens.schema.json")
    graph = load_json(CONTENT_DIR / "graph_edges.json")

    known_graph_nodes = {n["id"] for n in graph.get("nodes", [])}
    loaded_nodes = {}
    loaded_templates = {}

    for node_path in sorted(CONTENT_DIR.glob("subjects/*/nodes/*.json")):
        rel = node_path.relative_to(ROOT).as_posix()
        data = load_json(node_path)
        validate_against_schema(data, node_schema, rel, errors)
        loaded_nodes[data.get("id", rel)] = (rel, data)

    for tpl_path in sorted(CONTENT_DIR.glob("subjects/*/templates/*.json")):
        rel = tpl_path.relative_to(ROOT).as_posix()
        data = load_json(tpl_path)
        validate_against_schema(data, template_schema, rel, errors)
        loaded_templates[data.get("template_id", rel)] = (rel, data)

        binding = data.get("systems_lens_binding", {})
        if "initial_snapshot" in binding:
            validate_against_schema(binding["initial_snapshot"], lens_schema, f"{rel}::initial_snapshot", errors)
        for idx, snap in enumerate(binding.get("reveal_steps", [])):
            validate_against_schema(snap, lens_schema, f"{rel}::reveal_steps[{idx}]", errors)

    for node_id, (rel, data) in loaded_nodes.items():
        if node_id not in known_graph_nodes:
            errors.append(f"[{rel}] node_id '{node_id}' is not registered in content/graph_edges.json")
        for tid in data.get("template_ids", []):
            if tid not in loaded_templates:
                errors.append(f"[{rel}] template_id '{tid}' not found under content/subjects/*/templates/")
        for prereq in data.get("prerequisites", []):
            if prereq not in known_graph_nodes:
                errors.append(f"[{rel}] prerequisite '{prereq}' missing from content/graph_edges.json")
        for edge in data.get("bridge_edges", []):
            if edge["target"] not in known_graph_nodes:
                errors.append(f"[{rel}] bridge_edge target '{edge['target']}' missing from content/graph_edges.json")

    for edge in graph.get("edges", []):
        if edge["from"] not in known_graph_nodes:
            errors.append(f"[content/graph_edges.json] edge.from '{edge['from']}' not in nodes[]")
        if edge["to"] not in known_graph_nodes:
            errors.append(f"[content/graph_edges.json] edge.to '{edge['to']}' not in nodes[]")

    if errors:
        print("VALIDATION FAILED:")
        for e in errors:
            print(f"  - {e}")
        return 1

    mode = "full jsonschema Draft 2020-12" if HAS_JSONSCHEMA else "structural fallback"
    print(f"VALIDATION PASSED ({mode}): {len(known_graph_nodes)} graph nodes, {len(loaded_nodes)} node file(s), {len(loaded_templates)} template(s).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
