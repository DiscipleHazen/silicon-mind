---
trigger: glob
globs: "**/ui/**"
---
# UI, Volumetric 3D Silicon Viewport & Systems Lens Rules

Follow @[Design System](../../DESIGN.md) strictly for every screen, component, and visualizer in `ui/`.

## Non-Negotiable Enforcement
- **Single Source of Visual Tokens:** Import `ui/src/styles/tokens.css` and use CSS custom properties (`var(--...)`) exclusively. Never introduce raw hex/rgb colors inside component `.css`, `.ts`, or `.tsx` files. Three.js/Canvas visualizers MUST read live CSS variables via `getComputedStyle(document.documentElement)` so Settings theme switching updates 3D hardware scenes live.
- **Run Mechanical Gate:** After every UI edit, run `python scripts/check_design.py` alongside `npm --prefix ui run typecheck` and `npm --prefix ui run build`. Do not mark any UI task complete if `check_design.py` fails.
- **Strict Presentation Boundary:** Never implement FSRS-6 scheduling, DAG prerequisite scoring, or SQLite persistence in TypeScript—always go through the typed `core/ipc/` JSON-RPC bridge.
- **No AI SaaS Clichés or Debug Clutter:** No `backdrop-filter: blur`, no neon `box-shadow` glow halos, no `border-radius > 4px` on panes/buttons/inputs, no giant orange left-pane buttons, and never render `SYNC ...ms`, `MAPPED`, `MSVC`, or a redundant bottom-bar `LINE X` indicator alongside the code editor.

## Required Layout & Volumetric 3D Hardware Standards
- **Widescreen 4-Pane Docking (1440p / 1080p):**
  - Left Workstation (`~72%–75%`) + Vertical Draggable Splitter + Right Silicon Column (`~25%–28%`), with a `⤢` fullscreen expand toggle on both sides.
  - Left side splits horizontally (draggable) between the independently scrollable Top Lesson / Interactive Lab pane and the Bottom resizable Monaco C++20 Editor (`A-` / `A+` + `Ctrl+`/`Ctrl-` font scaling `12px–28px`).
  - Right side splits horizontally (draggable) between the Top-Right **Volumetric 3D Silicon Viewport** and the Bottom-Right **Hardware Inspector** (`VMEM`, `FRAME`, `REGS`, `BIG-O`).
- **Left Tabs:** Support `LESSON` (scrollable reading + inline Brilliant-style interactive checks + KaTeX), `INTERACTIVE LAB` (full-pane 3D/2D playground), `REVIEW PRIMER`, and `DRILLS`.
- **Volumetric 3D Hardware & 3-Level Semantic Zoom:**
  - Build hardware modules as thick **extruded 3D beveled blades** with physical depth, subtle metallic lighting, and crisp labels encapsulated **inside** each hardware face (`CanvasTexture` / SDF decals)—never thin flat 2D cards or overflowing text.
  - Support clickable 3-level zoom (`1 VMEM` Whole 64-Bit Virtual Memory Tower + CPU Die → `2 FRAME` Call Stack Frame Anatomy with Return Addr, Saved Old RBP chain, locals, padding, lifecycle → `3 BYTES` contiguous byte/array cells & bit breakdown) with mechanical slide-out animations and bidirectional Inspector sync.
- **Settings Menu (`⚙`):** Provide audio toggle/volume, 4 `data-theme` presets, `data-textures` toggle, Calling Convention / ABI toggle (`System V AMD64` vs. `Windows x64`), editor/lesson font scales, FSRS-6 retention, profile export/reset, and optional AI Tutor config.
