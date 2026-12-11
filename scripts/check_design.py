#!/usr/bin/env python3
"""Mechanical design-system linter for Silicon Mind ("Silicon Studio" v2.5).

Scans ui/src/ and fails with exit code 1 if any file violates DESIGN.md:
  - Raw hex/rgb/rgba colors outside ui/src/styles/tokens.css
  - Glassmorphism (backdrop-filter: blur)
  - Oversized border-radius (> 12px, excluding 50% tiny LEDs; prefer tokens.css vars)
  - Neon glow box-shadows (centered 0 0 >=5px bloom halos; grounded tactile shadows allowed)
  - Banned UI clutter strings ("SYNC ...ms", "MSVC", "MAPPED")
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
UI_SRC = ROOT / "ui" / "src"
TOKENS_REL = "ui/src/styles/tokens.css"

HEX_RE = re.compile(r"(?<![&\w])#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})\b")
RGB_RE = re.compile(r"\brgba?\s*\(")
BLUR_RE = re.compile(r"backdrop-filter\s*:\s*[^;]*blur\s*\(", re.IGNORECASE)
RADIUS_PX_RE = re.compile(r"border-radius\s*:\s*([0-9]+(?:\.[0-9]+)?)px", re.IGNORECASE)
GLOW_SHADOW_RE = re.compile(r"box-shadow\s*:\s*[^;]*(?:0\s+0\s+(?:[1-9][0-9]|[5-9])px)", re.IGNORECASE)

BANNED_LABELS = [
    (re.compile(r"\bSYNC\s+[0-9.]+ms\b"), "Banned debug clutter 'SYNC ...ms'"),
    (re.compile(r">\s*MAPPED\b|['\"`]MAPPED\b"), "Banned clutter label 'MAPPED'"),
    (re.compile(r"·\s*MSVC\b|\bMSVC\s*·|['\"`]MSVC['\"`]"), "Banned compiler vendor label 'MSVC' in UI chrome"),
]

SCAN_EXTS = {".css", ".scss", ".ts", ".tsx", ".jsx", ".js"}


def scan_file(path: Path, violations: list[str]) -> None:
    rel = path.relative_to(ROOT).as_posix()
    if rel == TOKENS_REL:
        return

    text = path.read_text(encoding="utf-8", errors="replace")
    for lineno, line in enumerate(text.splitlines(), start=1):
        if "design-check-ignore" in line:
            continue

        stripped = line.strip()
        is_comment = stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*")

        if not is_comment:
            if HEX_RE.search(line):
                violations.append(f"{rel}:{lineno}: Raw hex color found outside {TOKENS_REL} -> use var(--token)")
            if RGB_RE.search(line):
                violations.append(f"{rel}:{lineno}: Raw rgb()/rgba() found outside {TOKENS_REL} -> use var(--token)")
            if BLUR_RE.search(line):
                violations.append(f"{rel}:{lineno}: Forbidden glassmorphism 'backdrop-filter: blur(...)'")
            if GLOW_SHADOW_RE.search(line):
                violations.append(f"{rel}:{lineno}: Forbidden neon glow 'box-shadow'")

            for m in RADIUS_PX_RE.finditer(line):
                px = float(m.group(1))
                if px > 12.0:
                    violations.append(
                        f"{rel}:{lineno}: border-radius {px:g}px exceeds 12px Silicon Studio max (use var(--radius-control), var(--radius-panel), or var(--radius-card))"
                    )

            for pattern, msg in BANNED_LABELS:
                if pattern.search(line):
                    violations.append(f"{rel}:{lineno}: {msg}")


def main() -> int:
    if not UI_SRC.exists():
        print(f"DESIGN CHECK SKIPPED: {UI_SRC.relative_to(ROOT).as_posix()} does not exist yet.")
        return 0

    tokens_path = ROOT / TOKENS_REL
    violations: list[str] = []
    if not tokens_path.exists():
        violations.append(f"Missing master token sheet: {TOKENS_REL}")

    scanned = 0
    for path in sorted(UI_SRC.rglob("*")):
        if path.is_file() and path.suffix.lower() in SCAN_EXTS:
            scanned += 1
            scan_file(path, violations)

    if violations:
        print(f"DESIGN CHECK FAILED ({len(violations)} violation(s) across {scanned} files):")
        for v in violations:
            print(f"  - {v}")
        return 1

    print(f"DESIGN CHECK PASSED: {scanned} UI source file(s) conform to DESIGN.md & {TOKENS_REL}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
