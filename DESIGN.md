# Silicon Mind — Design System Specification ("Silicon Studio" v2)

Silicon Mind is a tactile, widescreen **computer-systems workstation and interactive learning instrument** built for 1440p and 1080p displays. It combines matte-graphite industrial hardware design (Swiss grid precision + subtle machined textures) with volumetric, interactive 3D computer-hardware visualization and clean, interactive lessons.

---

## 1. Visual Identity & Anti-AI-Slop Ban List

Every UI file in `ui/` MUST obey these visual invariants:

### Required Aesthetic Traits
- **Machined Surfaces with Subtle Texture:** Neutral dark-graphite tones (`--bg-chassis`, `--bg-panel`, `--bg-recessed`) layered with a subtle micro-dot grid (`--tex-micro-dot`) on workspace canvases and faint brushed-metal grain (`--tex-brushed-grain`) on slim toolbars and splitters.
- **Crisp Docked Geometry:** Full-bleed tiled workstation panes separated by `1px` hairlines (`--border-hairline`) and draggable splitter rails—never floating rounded SaaS cards.
- **Compact, Tactile Controls:** Toolbar buttons stay compact (`26px–30px` height, `2px–3px` border radius) with keyboard shortcut hints (`F5`, `F10`) and crisp hover borders.
- **Disciplined Color Language:** Keep the left lesson/editor calm and high-contrast. Reserve accents strictly for functional meaning:
  - `--accent-exec` (live executing C++ line, active stack/memory allocation, mastery progress)
  - `--accent-inspect` (selected/inspected 3D hardware blade, data bus, active tab underline)
  - `--accent-fault` (hardware faults only: integer overflow, dangling pointer, NULL/Guard segfault, cache miss spike)
Never render body, status, or footer text below 13.5px (var(--hud-font-size) minimum 14px) so labels stay comfortable at 1440p.

### Explicitly Banned Patterns (Enforced by `scripts/check_design.py`)
1. **No raw hex/rgb colors** in component `.css`, `.ts`, or `.tsx` files outside `ui/src/styles/tokens.css`. Three.js/Canvas visualizers MUST read live CSS variables via `getComputedStyle(document.documentElement)` so theme switching updates 3D hardware scenes automatically.
2. **No glassmorphism** (`backdrop-filter: blur(...)`).
3. **No neon glow drop shadows** (`box-shadow` with large blur/spread halos on panels or buttons).
4. **No oversized SaaS rounding** (`border-radius > 4px` on panes, buttons, inputs, or code bays; `50%` is allowed only on tiny status LEDs `<= 10px`).
5. **No developer/debug clutter in the HUD:** Never render `SYNC ...ms`, `MAPPED`, or compiler vendor labels like `MSVC` in visible lesson/editor chrome. Keep editor metadata minimal (`C++20 · x86-64`), and do not duplicate the executing line number in the bottom action bar when the editor gutter already highlights it.
6. **No giant orange/gradient CTA buttons** on the left workstation pane.

---

## 2. Widescreen Resizable 4-Pane Layout (1440p & 1080p)

```text
+-----------------------------------------------------------------------------------+
| [◀ ATLAS]  ● TIER 02 // SUBJECT · NODE TITLE      MASTERY [■■■□□] 60%  [SFX][AI][⚙] |
+-----------------------------------------------------+---+-------------------------+
| [LESSON] [INTERACTIVE LAB] [REVIEW PRIMER] [DRILLS] | ⤢ | [1 VMEM][2 FRAME][3 B] ⤢|
|                                                     |   |                         |
|  Scrollable Lesson & Inline 3D/2D Interactive       |   |  Volumetric 3D Silicon  |
|  Manipulatives (Brilliant-style widgets, KaTeX,     |   |  Viewport (Extruded 3D  |
|  clear typography, independent vertical scroll)     |   |  CPU Die, VMEM Tower,   |
|-----------------------------------------------------|   |  Call Frames & Bytes)   |
|  === Horizontal Draggable Splitter ===              |:::|  [◀][▶][▶|] ==■==  3/6  |
|-----------------------------------------------------|   |-------------------------+
|  main.cpp   C++20 · x86-64        [A-] 15px [A+]    |   |  === Horiz. Splitter ===|
|  Full-Height Resizable Monaco C++20 Editor          |   |-------------------------+
|  (Line-synced highlight to 3D Silicon Viewport)     |   | [VMEM][FRAME][REGS][O]  |
|                                                     |   | Synchronized Byte-Level |
|  [▶ Run F5] [↷ Step F10] [↺ Reset] [? Hint]         |   | Hardware Inspector      |
+-----------------------------------------------------+---+-------------------------+
```

### Layout & Docking Rules
- **Default Proportions (1440p / 1080p):**
  - Left Workstation: `72%–75%` width; Right Silicon Column: `25%–28%` width (min `340px`).
  - Left Vertical Split: Top scrollable Lesson/Interactive pane (`~45%`) + Bottom resizable C++20 Code Editor (`~55%`), separated by a smooth `8px` horizontal draggable splitter.
  - Right Vertical Split: Top 3D Silicon Viewport (`~58%`) + Bottom Hardware Inspector (`~42%`), separated by a smooth `8px` horizontal draggable splitter.
- **Fullscreen Expand (`⤢`):** Both the Left Workstation and the Right 3D Silicon Column include a `⤢` toggle button to expand that side to `100%` of the workspace—letting learners orbit the 3D machine across a full 1440p monitor or code full-screen, then snap cleanly back to split view.
- **Independent Scrolling:** The top-left lesson/reading pane scrolls independently from the bottom-left code editor and the right-hand inspector.

---

## 3. Left Workstation: Lessons, Interactive Lab & Resizable Editor

### Four Clean Tabs
1. **`LESSON`** — Clean, spacious conceptual reading (`15px–16px` body, KaTeX math, real-world examples) with **inline Brilliant-style interactive widgets** embedded directly in the lesson flow.
2. **`INTERACTIVE LAB`** — Dedicated full-pane 3D/2D interactive playground for the active node (rotating 3D arrays/cubes to see row-major flattening, dragging vectors/matrices, toggling logic gates, stepping permutation trees, tuning physics sliders).
3. **`REVIEW PRIMER`** — College-style prerequisite refresher (2–4 concise recap bullets, clickable links to prerequisite nodes, optional micro-warmup). Badged when prerequisite mastery `< 70%`, never blocking access.
4. **`DRILLS`** — Focused FSRS-6 practice queue across all 9 interactive modes.

### Resizable Code Editor Controls
- Compact `A-` / `15px` / `A+` controls in the editor header plus keyboard zoom (`Ctrl+=` / `Ctrl+-` / `Ctrl+0`) across `12px–28px`, persisted per SQLite profile.

---

## 4. Right Column: Volumetric 3D Silicon Viewport & 3-Level Semantic Zoom

### True 3D Hardware Craft (Three.js / WebGL)
- **Extruded Volumetric Geometry — Never Flat 2D Cards:** Every hardware subsystem (CPU Die, Virtual Memory segments, Call Stack frames, Heap buffers, contiguous array cells) is built as a **thick extruded 3D beveled hardware module/blade** with anodized lighting, physical depth, pin/bus connectors, and circuit traces.
- **Encapsulated Hardware Labels:** Segment titles, permissions (`RW-`, `R-X`, `R--`), register values, and slot names MUST be rendered cleanly **inside** the front/top bevel face of each 3D block (using crisp Three.js `CanvasTexture` / SDF silkscreen decals with generous padding—never overflowing or misaligned outside the geometry).
- **Mechanical Interaction:** Drag to orbit freely, scroll to zoom, and **click any 3D blade** to physically slide it outward like a server cartridge while smoothly gliding the camera to inspect its internals.

### The 3 Zoom Levels (Clickable Breadcrumb: `1 VMEM › 2 FRAME › 3 BYTES`)

1. **`1 VMEM` — Whole Program in 64-Bit Virtual Memory (`0xFFFF...` → `0x0000`):**
   - Renders the complete process address space as a vertical stack of extruded 3D hardware blades alongside a sculpted 3D **CPU Die** (`RIP`, `RBP`, `RSP`, `RAX`, arg registers):
     1. **Kernel Space (`Ring 0`)** — hardware-protected OS kernel, page tables, drivers.
     2. **Stack (`RW-`, grows down `↓`)** — active per-thread LIFO call frames.
     3. **Shared Libs / `mmap`** — `.dll`/`.so` & mapped files.
     4. **Heap (`RW-`, grows up `↑`)** — dynamic objects, buffers, `std::vector` payloads.
     5. **`.bss` & `.data` (`RW-`)** — zero-initialized and initialized globals/statics.
     6. **`.rodata` (`R--`)** — string literals, `const` globals, vtables.
     7. **`.text` (`R-X`)** — compiled CPU instructions targeted by live `RIP` bus trace.
     8. **NULL / Guard (`0x0`)** — unmapped segfault trap base plate.
   - Animates curved 3D pointer arcs from Stack handles (e.g., `int*` or `std::vector` header) down to their Heap payloads, and visualizes `W^X` (Write XOR Execute) memory protection.

2. **`2 FRAME` — 64-Bit Call Stack Frame Anatomy:**
   - Clicking the 3D Stack blade zooms straight into extruded call-frame slabs:
     - **Caller Frame (Paused)** above **Active Frame (Running)** with a live curved **Frame-Pointer Chain** arc connecting `Saved Old RBP` up to the caller's base.
     - Explicit extruded slabs for **Return Address (8 B)**, **Saved Old RBP (8 B)**, **Saved Registers**, **Local Variables (`[RBP - n]`)**, **16-Byte Alignment Padding**, optional **32-Byte Win64 Shadow Space** (when Windows x64 ABI is selected), and **Free Stack Space** toward the Guard Page.
     - Docked 3D **CPU Registers Plate** (`RIP`, `RBP`, `RSP`, `RAX`, arg registers) + **Call Lifecycle** strip (`1. Prologue` → `2. Active` → `3. Epilogue`) demonstrating `O(1)` instant free without zeroing, dangling-pointer risks, and recursion depth.

3. **`3 BYTES` — Contiguous Memory, Stride & Bit Inspection:**
   - Clicking any variable, array, or heap allocation (e.g., `int arr[4]`) slides out flush contiguous byte blocks (4 × 4 B = 16 contiguous bytes), highlighting pointer stride (`base + i * sizeof(T)`), little-endian raw hex bytes, and individual bits (including IEEE 754 float fields or 64-bit overflow flags).

### Bottom-Right: Synchronized Hardware Inspector
- Tabs: **`VMEM`**, **`FRAME`**, **`REGS`**, **`BIG-O`** (with automatic byte-level detail on click).
- **Bidirectional Sync:** Clicking a 3D blade focuses its exact rows in the Inspector; clicking an Inspector row slides out and focuses that 3D blade in the Viewport.

---

## 5. Settings Menu (`⚙` Modal / Drawer)

Accessible from the top-right HUD gear icon (`⚙`) on every screen, persisted per local SQLite profile:
- **Audio & Feedback:** Master SFX toggle, volume slider, UI hover click toggle.
- **Color Scheme (`data-theme` in `tokens.css`):**
  1. `silicon-studio` *(Default)* — Matte graphite + Phosphor Teal (`#45B89E`) + Ice Signal Blue (`#38BDF8`)
  2. `oscilloscope-amber` — Charcoal + Warm Phosphor Amber (`#E59A3C`) + Steel Cyan (`#67B7D1`)
  3. `monochrome-lab` — Neutral obsidian + Crisp Chalk White (`#E6E8EC`) + Muted Silver (`#9BA3B0`)
  4. `high-contrast` — Jet black + High-visibility Emerald & Sky
- **Hardware Architecture / ABI:** Calling Convention toggle (`System V AMD64` vs. `Windows x64` with 32-byte shadow space).
- **Typography & Surface:** Default code editor font size (`12px–28px`), lesson text scale (`90%–130%`), subtle surface texture toggle (`data-textures="on"|"off"`).
- **Spaced Repetition (FSRS-6):** Target retention slider (`70%–97%`, default `90%`), Review Primer auto-badge threshold.
- **Data & Safety:** Export Profile JSON backup, Reset Progress (requires typing `RESET`).
- **Optional AI Tutor:** Enable/Disable AI drawer, Gemini API Key or local OpenAI-compatible endpoint (e.g., Ollama).
