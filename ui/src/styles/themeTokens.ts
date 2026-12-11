// Live runtime reader for Silicon Studio v2 CSS custom properties in tokens.css.
// Contains ZERO hardcoded hex or rgb()/rgba() literals so theme changes propagate live to Three.js/Canvas/SVG.

export interface SiliconThemeColors {
  bgChassis: string
  bgPanel: string
  bgElevated: string
  bgRecessed: string
  bgViewport3d: string
  borderHairline: string
  borderControl: string
  textPrimary: string
  textSecondary: string
  textMuted: string
  accentExec: string
  accentExecSoft: string
  accentExecSurface: string
  accentInspect: string
  accentInspectSoft: string
  accentInspectSurface: string
  accentFault: string
  accentFaultSoft: string
  segKernel: string
  segKernelSurface: string
  segStack: string
  segStackSurface: string
  segMmap: string
  segMmapSurface: string
  segHeap: string
  segHeapSurface: string
  segStatic: string
  segStaticSurface: string
  segText: string
  segTextSurface: string
  segGuard: string
  segGuardSurface: string
  bgAtlasTop: string
  bgAtlasBottom: string
  metalPlatform: string
  metalPlatformRim: string
  metalChipBody: string
  metalChipCollar: string
  accentBrass: string
  accentCopper: string
  lightStudioKey: string
  lightStudioFill: string
  lightStudioRim: string
  lightStudioHemiSky: string
  lightStudioHemiGround: string
  tiers: readonly [string, string, string, string, string, string]
}

function readToken(styles: CSSStyleDeclaration, name: string, keywordFallback: string): string {
  const value = styles.getPropertyValue(name).trim()
  return value.length > 0 ? value : keywordFallback
}

export function readSiliconThemeColors(): SiliconThemeColors {
  const styles = window.getComputedStyle(document.documentElement)

  return {
    bgChassis: readToken(styles, '--bg-chassis', 'black'),
    bgPanel: readToken(styles, '--bg-panel', 'black'),
    bgElevated: readToken(styles, '--bg-elevated', 'dimgray'),
    bgRecessed: readToken(styles, '--bg-recessed', 'black'),
    bgViewport3d: readToken(styles, '--bg-viewport-3d', 'black'),
    borderHairline: readToken(styles, '--border-hairline', 'gray'),
    borderControl: readToken(styles, '--border-control', 'gray'),
    textPrimary: readToken(styles, '--text-primary', 'white'),
    textSecondary: readToken(styles, '--text-secondary', 'silver'),
    textMuted: readToken(styles, '--text-muted', 'gray'),
    accentExec: readToken(styles, '--accent-exec', 'mediumaquamarine'),
    accentExecSoft: readToken(styles, '--accent-exec-soft', 'aquamarine'),
    accentExecSurface: readToken(styles, '--accent-exec-surface', 'darkslategray'),
    accentInspect: readToken(styles, '--accent-inspect', 'deepskyblue'),
    accentInspectSoft: readToken(styles, '--accent-inspect-soft', 'lightskyblue'),
    accentInspectSurface: readToken(styles, '--accent-inspect-surface', 'midnightblue'),
    accentFault: readToken(styles, '--accent-fault', 'tomato'),
    accentFaultSoft: readToken(styles, '--accent-fault-soft', 'lightsalmon'),
    segKernel: readToken(styles, '--seg-kernel', 'rosybrown'),
    segKernelSurface: readToken(styles, '--seg-kernel-surface', 'darkslategray'),
    segStack: readToken(styles, '--seg-stack', 'mediumaquamarine'),
    segStackSurface: readToken(styles, '--seg-stack-surface', 'darkslategray'),
    segMmap: readToken(styles, '--seg-mmap', 'slategray'),
    segMmapSurface: readToken(styles, '--seg-mmap-surface', 'darkslategray'),
    segHeap: readToken(styles, '--seg-heap', 'deepskyblue'),
    segHeapSurface: readToken(styles, '--seg-heap-surface', 'darkslategray'),
    segStatic: readToken(styles, '--seg-static', 'silver'),
    segStaticSurface: readToken(styles, '--seg-static-surface', 'darkslategray'),
    segText: readToken(styles, '--seg-text', 'skyblue'),
    segTextSurface: readToken(styles, '--seg-text-surface', 'darkslategray'),
    segGuard: readToken(styles, '--seg-guard', 'salmon'),
    segGuardSurface: readToken(styles, '--seg-guard-surface', 'maroon'),
    bgAtlasTop: readToken(styles, '--bg-atlas-top', 'darkslategray'),
    bgAtlasBottom: readToken(styles, '--bg-atlas-bottom', 'black'),
    metalPlatform: readToken(styles, '--metal-platform', 'darkslategray'),
    metalPlatformRim: readToken(styles, '--metal-platform-rim', 'slategray'),
    metalChipBody: readToken(styles, '--metal-chip-body', 'darkslategray'),
    metalChipCollar: readToken(styles, '--metal-chip-collar', 'slategray'),
    accentBrass: readToken(styles, '--accent-brass', 'goldenrod'),
    accentCopper: readToken(styles, '--accent-copper', 'peru'),
    lightStudioKey: readToken(styles, '--light-studio-key', 'bisque'),
    lightStudioFill: readToken(styles, '--light-studio-fill', 'lightskyblue'),
    lightStudioRim: readToken(styles, '--light-studio-rim', 'lavender'),
    lightStudioHemiSky: readToken(styles, '--light-studio-hemi-sky', 'lightsteelblue'),
    lightStudioHemiGround: readToken(styles, '--light-studio-hemi-ground', 'darkslategray'),
    tiers: [
      readToken(styles, '--tier-0', 'mediumpurple'),
      readToken(styles, '--tier-1', 'deepskyblue'),
      readToken(styles, '--tier-2', 'mediumaquamarine'),
      readToken(styles, '--tier-3', 'gold'),
      readToken(styles, '--tier-4', 'hotpink'),
      readToken(styles, '--tier-5', 'coral'),
    ],
  }
}
