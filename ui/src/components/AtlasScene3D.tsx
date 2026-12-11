import { useCallback, useEffect, useMemo, useRef, useState } from 'react'
import * as THREE from 'three'
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js'
import { RoomEnvironment } from 'three/examples/jsm/environments/RoomEnvironment.js'
import { RoundedBoxGeometry } from 'three/examples/jsm/geometries/RoundedBoxGeometry.js'
import { soundEngine } from '../audio/soundEngine'
import type { EvaluatedEdge, EvaluatedNode, MapState } from '../ipc/types'
import { readSiliconThemeColors, type SiliconThemeColors } from '../styles/themeTokens'

export interface AtlasScene3DProps {
  mapState: MapState | null
  themeKey: string
  selectedNodeId: string | null
  hoveredNodeId: string | null
  inspectorCollapsed: boolean
  onHoverNode: (nodeId: string | null) => void
  onSelectNode: (nodeId: string) => void
  onOpenNode: (nodeId: string) => void
  onToggleInspector: () => void
}

interface TierLayoutInfo {
  tier: number
  name: string
  illumination: number
  y: number
  color: string
}

interface NodeLayout3D {
  node: EvaluatedNode
  tierY: number
  position: THREE.Vector3
  tierColor: string
}

interface ChipRuntime {
  node: EvaluatedNode
  group: THREE.Group
  basePos: THREE.Vector3
  dieMat: THREE.MeshStandardMaterial
  haloMat: THREE.MeshBasicMaterial
  haloMesh: THREE.Mesh
  hitMeshes: THREE.Object3D[]
  lift: number
  liftVel: number
  scale: number
  scaleVel: number
  emissiveCurrent: number
}

interface ConduitRuntime {
  edge: EvaluatedEdge
  curve: THREE.CatmullRomCurve3
  tubeMat: THREE.MeshStandardMaterial
  dashMat?: THREE.MeshBasicMaterial
  dashTexture?: THREE.CanvasTexture
  pulseMesh: THREE.Mesh
  pulseMat: THREE.MeshBasicMaterial
  phase: number
  baseSpeed: number
  baseEmissive: number
}

const PLATFORM_WIDTH = 7.4
const PLATFORM_HEIGHT = 0.34
const PLATFORM_DEPTH = 3.9
const TIER_VERTICAL_STEP = 2.45

const SPRING_K = 260
const SPRING_D = 18

function tierColorFromPalette(tier: number, colors: SiliconThemeColors): string {
  const idx = Math.max(0, Math.min(colors.tiers.length - 1, Math.round(tier)))
  return colors.tiers[idx]
}

function tierDisplayName(tier: number, mapState: MapState | null): string {
  const found = mapState?.tiers.find((t) => t.tier === tier)
  if (found?.name) {
    return found.name
  }
  switch (tier) {
    case 0:
      return 'Formal Foundations'
    case 1:
      return 'Mathematical Bedrock'
    case 2:
      return 'Silicon & Hardware'
    case 3:
      return 'Execution & Machines'
    case 4:
      return 'Theory & Information'
    default:
      return 'Simulation & Worlds'
  }
}

function computeAtlasLayout(
  mapState: MapState | null,
  colors: SiliconThemeColors,
): { tiers: TierLayoutInfo[]; nodes: NodeLayout3D[]; nodeMap: Map<string, NodeLayout3D> } {
  const rawNodes = mapState?.nodes ?? []
  if (rawNodes.length === 0) {
    return { tiers: [], nodes: [], nodeMap: new Map() }
  }

  const tierSet = new Set<number>()
  for (const n of rawNodes) {
    tierSet.add(n.tier)
  }
  const sortedTiers = Array.from(tierSet).sort((a, b) => a - b)
  const midIdx = (sortedTiers.length - 1) / 2

  const tiers: TierLayoutInfo[] = sortedTiers.map((tierNum, idx) => {
    const tierState = mapState?.tiers.find((t) => t.tier === tierNum)
    return {
      tier: tierNum,
      name: tierDisplayName(tierNum, mapState),
      illumination: tierState?.illumination ?? 0,
      y: (idx - midIdx) * TIER_VERTICAL_STEP,
      color: tierColorFromPalette(tierNum, colors),
    }
  })

  const tierYByNum = new Map<number, number>()
  for (const t of tiers) {
    tierYByNum.set(t.tier, t.y)
  }

  // Group nodes per tier deterministically
  const grouped = new Map<number, EvaluatedNode[]>()
  for (const n of rawNodes) {
    const list = grouped.get(n.tier) ?? []
    list.push(n)
    grouped.set(n.tier, list)
  }

  const nodes: NodeLayout3D[] = []
  const nodeMap = new Map<string, NodeLayout3D>()

  for (const [tierNum, list] of grouped.entries()) {
    const tierY = tierYByNum.get(tierNum) ?? 0
    const count = list.length
    const tierColor = tierColorFromPalette(tierNum, colors)

    list.forEach((node, idx) => {
      let x = 0
      let z = 0

      if (count === 1) {
        x = 0
        z = 0
      } else if (count === 2) {
        x = idx === 0 ? -1.92 : 1.92
        z = idx === 0 ? 0.22 : -0.18
      } else {
        const span = Math.min(5.2, (count - 1) * 2.1)
        const frac = count > 1 ? idx / (count - 1) : 0.5
        x = -span / 2 + frac * span
        z = Math.sin((frac - 0.5) * Math.PI) * 0.45
      }

      const item: NodeLayout3D = {
        node,
        tierY,
        position: new THREE.Vector3(x, tierY + PLATFORM_HEIGHT * 0.5 + 0.14, z),
        tierColor,
      }
      nodes.push(item)
      nodeMap.set(node.id, item)
    })
  }

  return { tiers, nodes, nodeMap }
}

/**
 * Generates a brushed anodized PCB deck texture strictly from themeTokens (zero raw colors).
 */
function createPlatformDeckTexture(
  colors: SiliconThemeColors,
  tierColor: string,
): THREE.CanvasTexture {
  const canvas = document.createElement('canvas')
  canvas.width = 512
  canvas.height = 256
  const ctx = canvas.getContext('2d')

  if (ctx) {
    ctx.fillStyle = colors.metalPlatform
    ctx.fillRect(0, 0, canvas.width, canvas.height)

    // Subtle machined micro-grid
    ctx.strokeStyle = colors.metalPlatformRim
    ctx.globalAlpha = 0.22
    ctx.lineWidth = 1
    for (let x = 24; x < canvas.width; x += 24) {
      ctx.beginPath()
      ctx.moveTo(x, 12)
      ctx.lineTo(x, canvas.height - 12)
      ctx.stroke()
    }
    for (let y = 24; y < canvas.height; y += 24) {
      ctx.beginPath()
      ctx.moveTo(12, y)
      ctx.lineTo(canvas.width - 12, y)
      ctx.stroke()
    }

    // Subtle etched circuit bus traces in copper & tier tint
    ctx.strokeStyle = colors.accentCopper
    ctx.globalAlpha = 0.24
    ctx.lineWidth = 2
    const traceYs = [52, 128, 204]
    for (const ty of traceYs) {
      ctx.beginPath()
      ctx.moveTo(36, ty)
      ctx.lineTo(148, ty)
      ctx.lineTo(172, ty + (ty === 204 ? -16 : 16))
      ctx.lineTo(340, ty + (ty === 204 ? -16 : 16))
      ctx.lineTo(364, ty)
      ctx.lineTo(476, ty)
      ctx.stroke()
    }

    // Perimeter recessed hairline in tier color
    ctx.strokeStyle = tierColor
    ctx.globalAlpha = 0.42
    ctx.lineWidth = 3
    ctx.strokeRect(14, 14, canvas.width - 28, canvas.height - 28)

    // Corner brass alignment fiducials
    ctx.fillStyle = colors.accentBrass
    ctx.globalAlpha = 0.7
    const pads: Array<[number, number]> = [
      [26, 26],
      [canvas.width - 26, 26],
      [26, canvas.height - 26],
      [canvas.width - 26, canvas.height - 26],
    ]
    for (const [px, py] of pads) {
      ctx.beginPath()
      ctx.arc(px, py, 6, 0, Math.PI * 2)
      ctx.fill()
    }

    ctx.globalAlpha = 1
  }

  const texture = new THREE.CanvasTexture(canvas)
  texture.colorSpace = THREE.SRGBColorSpace
  texture.anisotropy = 4
  texture.needsUpdate = true
  return texture
}

/**
 * Generates an etched silicon die top face texture strictly from themeTokens (zero raw colors).
 */
function createChipDieTexture(
  colors: SiliconThemeColors,
  tierColor: string,
  tier: number,
): THREE.CanvasTexture {
  const canvas = document.createElement('canvas')
  canvas.width = 256
  canvas.height = 192
  const ctx = canvas.getContext('2d')

  if (ctx) {
    ctx.fillStyle = colors.bgRecessed
    ctx.fillRect(0, 0, canvas.width, canvas.height)

    // Subtle glowing die wash
    ctx.fillStyle = tierColor
    ctx.globalAlpha = 0.24
    ctx.fillRect(10, 10, canvas.width - 20, canvas.height - 20)

    // Micro-core architectural blocks (ALU / Cache / Control quadrants)
    ctx.strokeStyle = tierColor
    ctx.globalAlpha = 0.65
    ctx.lineWidth = 2.5
    ctx.strokeRect(18, 18, canvas.width - 36, canvas.height - 36)

    ctx.globalAlpha = 0.42
    ctx.lineWidth = 1.5
    ctx.strokeRect(30, 30, 88, 56)
    ctx.strokeRect(138, 30, 88, 56)
    ctx.strokeRect(30, 104, 196, 56)

    // Fine internal bus traces
    ctx.strokeStyle = colors.textPrimary
    ctx.globalAlpha = 0.35
    for (let x = 44; x <= 104; x += 15) {
      ctx.beginPath()
      ctx.moveTo(x, 38)
      ctx.lineTo(x, 78)
      ctx.stroke()
    }
    for (let y = 116; y <= 148; y += 10) {
      ctx.beginPath()
      ctx.moveTo(42, y)
      ctx.lineTo(214, y)
      ctx.stroke()
    }

    // Silkscreen corner die code
    ctx.fillStyle = colors.textPrimary
    ctx.globalAlpha = 0.9
    ctx.font = 'bold 24px "JetBrains Mono", Consolas, monospace'
    ctx.textBaseline = 'middle'
    ctx.fillText(`T${tier}`, 152, 58)

    ctx.globalAlpha = 1
  }

  const texture = new THREE.CanvasTexture(canvas)
  texture.colorSpace = THREE.SRGBColorSpace
  texture.anisotropy = 4
  texture.needsUpdate = true
  return texture
}

/**
 * Generates a repeating segmented energy dash texture strictly from themeTokens.
 */
function createBridgeDashTexture(colors: SiliconThemeColors): THREE.CanvasTexture {
  const canvas = document.createElement('canvas')
  canvas.width = 128
  canvas.height = 16
  const ctx = canvas.getContext('2d')

  if (ctx) {
    ctx.clearRect(0, 0, canvas.width, canvas.height)
    ctx.fillStyle = colors.accentInspectSoft
    ctx.globalAlpha = 0.95
    ctx.fillRect(8, 2, 52, 12)
    ctx.fillStyle = colors.accentInspect
    ctx.globalAlpha = 0.55
    ctx.fillRect(60, 4, 18, 8)
    ctx.globalAlpha = 1
  }

  const texture = new THREE.CanvasTexture(canvas)
  texture.wrapS = THREE.RepeatWrapping
  texture.wrapT = THREE.ClampToEdgeWrapping
  texture.repeat.set(9, 1)
  texture.colorSpace = THREE.SRGBColorSpace
  texture.needsUpdate = true
  return texture
}

function buildConduitCurve(
  from: NodeLayout3D,
  to: NodeLayout3D,
  edge: EvaluatedEdge,
): THREE.CatmullRomCurve3 {
  const start = from.position.clone()
  const end = to.position.clone()

  if (!edge.cross_tier && Math.abs(start.y - end.y) < 0.25) {
    // Same-tier prerequisite conduit: smooth arched bridge across the deck
    const dir = new THREE.Vector3().subVectors(end, start).normalize()
    const p0 = start.clone().addScaledVector(dir, 0.85).add(new THREE.Vector3(0, 0.06, 0))
    const p3 = end.clone().addScaledVector(dir, -0.85).add(new THREE.Vector3(0, 0.06, 0))
    const mid = p0.clone().lerp(p3, 0.5)
    const p1 = p0.clone().lerp(mid, 0.55).add(new THREE.Vector3(0, 0.42, 0.42))
    const p2 = p3.clone().lerp(mid, 0.55).add(new THREE.Vector3(0, 0.42, 0.42))
    return new THREE.CatmullRomCurve3([p0, p1, p2, p3])
  }

  // Cross-tier bridge conduit: sculptural smooth outer arc sweeping cleanly around deck rims
  const sideSign = start.x + end.x >= 0 ? 1 : -1
  const spanY = Math.abs(end.y - start.y)
  const swingX = sideSign * (spanY > 3.2 ? 3.55 : 2.95)
  const swingZ = spanY > 3.2 ? -1.45 : 1.35

  const p0 = start.clone().add(new THREE.Vector3(sideSign * 0.72, 0.14, swingZ * 0.25))
  const p3 = end.clone().add(new THREE.Vector3(sideSign * 0.65, 0.06, swingZ * 0.2))

  const p1 = new THREE.Vector3(
    THREE.MathUtils.lerp(p0.x, swingX, 0.72),
    THREE.MathUtils.lerp(p0.y, p3.y, 0.28),
    swingZ,
  )
  const p2 = new THREE.Vector3(
    THREE.MathUtils.lerp(p3.x, swingX, 0.78),
    THREE.MathUtils.lerp(p0.y, p3.y, 0.74),
    swingZ * 0.9,
  )

  return new THREE.CatmullRomCurve3([p0, p1, p2, p3])
}

export function AtlasScene3D({
  mapState,
  themeKey,
  selectedNodeId,
  hoveredNodeId,
  inspectorCollapsed,
  onHoverNode,
  onSelectNode,
  onOpenNode,
  onToggleInspector,
}: AtlasScene3DProps) {
  const mountRef = useRef<HTMLDivElement | null>(null)
  const [webglFailed, setWebglFailed] = useState<boolean>(false)

  // Stable refs for reactive state read inside requestAnimationFrame without recreating WebGLRenderer
  const hoveredIdRef = useRef<string | null>(hoveredNodeId)
  const selectedIdRef = useRef<string | null>(selectedNodeId)
  const callbacksRef = useRef({ onHoverNode, onSelectNode, onOpenNode })

  useEffect(() => {
    hoveredIdRef.current = hoveredNodeId
    selectedIdRef.current = selectedNodeId
    callbacksRef.current = { onHoverNode, onSelectNode, onOpenNode }
  }, [hoveredNodeId, selectedNodeId, onHoverNode, onSelectNode, onOpenNode])

  // Direct DOM refs for 3D-projected HTML labels (updated per-frame with zero React re-renders)
  const chipLabelRefs = useRef<Map<string, HTMLDivElement>>(new Map())
  const tierLabelRefs = useRef<Map<number, HTMLDivElement>>(new Map())

  // Camera reset trigger ref
  const resetCameraFnRef = useRef<(() => void) | null>(null)
  const triggerBounceFnRef = useRef<((nodeId: string) => void) | null>(null)

  const activeTiers = useMemo(() => {
    const rawNodes = mapState?.nodes ?? []
    const unique = Array.from(new Set(rawNodes.map((n) => n.tier))).sort((a, b) => a - b)
    return unique.map((tierNum) => ({
      tier: tierNum,
      name: tierDisplayName(tierNum, mapState),
    }))
  }, [mapState])

  // Bounce chip when selected from Inspector list as well
  const prevSelectedRef = useRef<string | null>(selectedNodeId)
  useEffect(() => {
    if (selectedNodeId && selectedNodeId !== prevSelectedRef.current) {
      triggerBounceFnRef.current?.(selectedNodeId)
    }
    prevSelectedRef.current = selectedNodeId
  }, [selectedNodeId])

  useEffect(() => {
    const container = mountRef.current
    if (!container || !mapState || mapState.nodes.length === 0) {
      return
    }

    const colors = readSiliconThemeColors()
    const layout = computeAtlasLayout(mapState, colors)
    if (layout.nodes.length === 0) {
      return
    }

    let renderer: THREE.WebGLRenderer
    try {
      renderer = new THREE.WebGLRenderer({
        antialias: true,
        alpha: true,
        powerPreference: 'high-performance',
      })
    } catch {
      setWebglFailed(true)
      return
    }

    setWebglFailed(false)
    renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2))
    renderer.toneMapping = THREE.ACESFilmicToneMapping
    renderer.toneMappingExposure = 1.14
    renderer.shadowMap.enabled = true
    renderer.shadowMap.type = THREE.PCFSoftShadowMap
    renderer.domElement.className = 'atlas-3d-canvas'

    const initialW = Math.max(container.clientWidth, 320)
    const initialH = Math.max(container.clientHeight, 260)
    renderer.setSize(initialW, initialH)

    container.innerHTML = ''
    container.appendChild(renderer.domElement)

    const scene = new THREE.Scene()

    // Guard #1: Procedural Studio Softbox IBL Reflections via RoomEnvironment + PMREMGenerator
    const pmremGenerator = new THREE.PMREMGenerator(renderer)
    const roomEnvironment = new RoomEnvironment()
    const envRT = pmremGenerator.fromScene(roomEnvironment, 0.04)
    scene.environment = envRT.texture
    scene.environmentIntensity = 0.78

    // Telephoto studio FOV (36 deg) keeps chamfered silicon blocks chunky and Pixar-proportioned
    const camera = new THREE.PerspectiveCamera(36, initialW / initialH, 0.1, 100)

    const controls = new OrbitControls(camera, renderer.domElement)
    controls.enableDamping = true
    controls.dampingFactor = 0.075
    controls.enablePan = true
    controls.minDistance = 4.8
    controls.maxDistance = 20
    controls.maxPolarAngle = Math.PI * 0.48
    controls.minPolarAngle = 0.22

    // Studio 3-Point Lighting + Hemisphere Bounce (all colors from tokens.css)
    const hemiLight = new THREE.HemisphereLight(
      new THREE.Color(colors.lightStudioHemiSky),
      new THREE.Color(colors.lightStudioHemiGround),
      0.85,
    )
    scene.add(hemiLight)

    const keyLight = new THREE.DirectionalLight(new THREE.Color(colors.lightStudioKey), 1.85)
    keyLight.position.set(7.5, 11.5, 8.5)
    keyLight.castShadow = true
    keyLight.shadow.mapSize.set(1024, 1024)
    keyLight.shadow.camera.near = 2
    keyLight.shadow.camera.far = 30
    keyLight.shadow.camera.left = -7.5
    keyLight.shadow.camera.right = 7.5
    keyLight.shadow.camera.top = 7.5
    keyLight.shadow.camera.bottom = -7.5
    keyLight.shadow.bias = -0.0005
    scene.add(keyLight)

    const fillLight = new THREE.DirectionalLight(new THREE.Color(colors.lightStudioFill), 0.9)
    fillLight.position.set(-8.5, 4.5, 5.5)
    scene.add(fillLight)

    const rimLight = new THREE.DirectionalLight(new THREE.Color(colors.lightStudioRim), 1.15)
    rimLight.position.set(-4.0, 7.5, -8.5)
    scene.add(rimLight)

    const disposableGeometries: THREE.BufferGeometry[] = []
    const disposableMaterials: THREE.Material[] = []
    const disposableTextures: THREE.Texture[] = []

    const trackGeo = <T extends THREE.BufferGeometry>(g: T): T => {
      disposableGeometries.push(g)
      return g
    }
    const trackMat = <T extends THREE.Material>(m: T): T => {
      disposableMaterials.push(m)
      return m
    }
    const trackTex = <T extends THREE.Texture>(t: T): T => {
      disposableTextures.push(t)
      return t
    }

    const worldRoot = new THREE.Group()
    scene.add(worldRoot)

    // -----------------------------------------------------------------------
    // 1. Chunky Beveled 3D Metallic Tier Platforms + Standoff Bus Columns
    // -----------------------------------------------------------------------
    const platformBodyGeo = trackGeo(
      new RoundedBoxGeometry(PLATFORM_WIDTH, PLATFORM_HEIGHT, PLATFORM_DEPTH, 5, 0.12),
    )
    const deckPlaneGeo = trackGeo(
      new THREE.PlaneGeometry(PLATFORM_WIDTH - 0.36, PLATFORM_DEPTH - 0.36),
    )
    const trimFrontGeo = trackGeo(new RoundedBoxGeometry(PLATFORM_WIDTH - 0.5, 0.055, 0.055, 2, 0.02))
    const trimSideGeo = trackGeo(new RoundedBoxGeometry(0.055, 0.055, PLATFORM_DEPTH - 0.5, 2, 0.02))

    const tierAnchors = new Map<number, THREE.Vector3>()

    for (const tierInfo of layout.tiers) {
      const tierGroup = new THREE.Group()
      tierGroup.position.set(0, tierInfo.y, 0)

      const bodyMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(colors.metalPlatform),
          metalness: 0.62,
          roughness: 0.34,
        }),
      )
      const slabMesh = new THREE.Mesh(platformBodyGeo, bodyMat)
      slabMesh.receiveShadow = true
      slabMesh.castShadow = true
      tierGroup.add(slabMesh)

      const deckTex = trackTex(createPlatformDeckTexture(colors, tierInfo.color))
      const deckMat = trackMat(
        new THREE.MeshStandardMaterial({
          map: deckTex,
          metalness: 0.42,
          roughness: 0.46,
        }),
      )
      const deckMesh = new THREE.Mesh(deckPlaneGeo, deckMat)
      deckMesh.rotation.x = -Math.PI / 2
      deckMesh.position.y = PLATFORM_HEIGHT * 0.5 + 0.004
      deckMesh.receiveShadow = true
      tierGroup.add(deckMesh)

      // Glowing anodized perimeter trim rail
      const trimMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(tierInfo.color),
          emissive: new THREE.Color(tierInfo.color),
          emissiveIntensity: 0.35 + tierInfo.illumination * 0.75,
          metalness: 0.4,
          roughness: 0.28,
        }),
      )
      const halfD = PLATFORM_DEPTH * 0.5 - 0.02
      const halfW = PLATFORM_WIDTH * 0.5 - 0.02

      const frontRail = new THREE.Mesh(trimFrontGeo, trimMat)
      frontRail.position.set(0, 0.02, halfD)
      tierGroup.add(frontRail)

      const backRail = new THREE.Mesh(trimFrontGeo, trimMat)
      backRail.position.set(0, 0.02, -halfD)
      tierGroup.add(backRail)

      const leftRail = new THREE.Mesh(trimSideGeo, trimMat)
      leftRail.position.set(-halfW, 0.02, 0)
      tierGroup.add(leftRail)

      const rightRail = new THREE.Mesh(trimSideGeo, trimMat)
      rightRail.position.set(halfW, 0.02, 0)
      tierGroup.add(rightRail)

      worldRoot.add(tierGroup)

      // Left-flank world anchor for projected tier tag
      tierAnchors.set(
        tierInfo.tier,
        new THREE.Vector3(-PLATFORM_WIDTH * 0.5 - 0.2, tierInfo.y + 0.05, PLATFORM_DEPTH * 0.45),
      )
    }

    // Vertical machined aluminum/brass corner standoff columns uniting multi-tier stack
    if (layout.tiers.length > 1) {
      const minY = layout.tiers[0].y
      const maxY = layout.tiers[layout.tiers.length - 1].y
      const colHeight = maxY - minY
      const midY = (minY + maxY) * 0.5

      const columnGeo = trackGeo(new THREE.CylinderGeometry(0.075, 0.075, colHeight, 16))
      const columnMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(colors.metalPlatformRim),
          metalness: 0.78,
          roughness: 0.26,
        }),
      )
      const brassCollarGeo = trackGeo(new THREE.CylinderGeometry(0.125, 0.125, 0.1, 16))
      const brassCollarMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(colors.accentBrass),
          metalness: 0.88,
          roughness: 0.22,
        }),
      )

      const colOffsets: Array<[number, number]> = [
        [-PLATFORM_WIDTH * 0.5 + 0.42, -PLATFORM_DEPTH * 0.5 + 0.38],
        [PLATFORM_WIDTH * 0.5 - 0.42, -PLATFORM_DEPTH * 0.5 + 0.38],
        [-PLATFORM_WIDTH * 0.5 + 0.42, PLATFORM_DEPTH * 0.5 - 0.38],
        [PLATFORM_WIDTH * 0.5 - 0.42, PLATFORM_DEPTH * 0.5 - 0.38],
      ]

      for (const [cx, cz] of colOffsets) {
        const col = new THREE.Mesh(columnGeo, columnMat)
        col.position.set(cx, midY, cz)
        col.castShadow = true
        worldRoot.add(col)

        for (const t of layout.tiers) {
          const collar = new THREE.Mesh(brassCollarGeo, brassCollarMat)
          collar.position.set(cx, t.y + PLATFORM_HEIGHT * 0.5 + 0.04, cz)
          worldRoot.add(collar)
        }
      }
    }

    // -----------------------------------------------------------------------
    // 2. Chunky Chamfered 3D Silicon Processor Modules (Curriculum Nodes)
    // -----------------------------------------------------------------------
    const substrateGeo = trackGeo(new RoundedBoxGeometry(1.82, 0.26, 1.36, 4, 0.075))
    const collarGeo = trackGeo(new RoundedBoxGeometry(1.48, 0.17, 1.08, 4, 0.055))
    const dieGeo = trackGeo(new RoundedBoxGeometry(1.06, 0.095, 0.74, 3, 0.032))
    const pinLongGeo = trackGeo(new RoundedBoxGeometry(0.1, 0.085, 0.18, 2, 0.024))
    const pinSideGeo = trackGeo(new RoundedBoxGeometry(0.18, 0.085, 0.1, 2, 0.024))
    const rivetGeo = trackGeo(new THREE.CylinderGeometry(0.045, 0.045, 0.05, 12))
    const ledTrackGeo = trackGeo(new RoundedBoxGeometry(0.92, 0.045, 0.045, 2, 0.015))
    const haloRingGeo = trackGeo(new THREE.RingGeometry(1.04, 1.16, 40))

    const sharedSubstrateMat = trackMat(
      new THREE.MeshStandardMaterial({
        color: new THREE.Color(colors.metalChipBody),
        metalness: 0.52,
        roughness: 0.38,
      }),
    )
    const sharedCollarMat = trackMat(
      new THREE.MeshStandardMaterial({
        color: new THREE.Color(colors.metalChipCollar),
        metalness: 0.74,
        roughness: 0.26,
      }),
    )
    const sharedBrassMat = trackMat(
      new THREE.MeshStandardMaterial({
        color: new THREE.Color(colors.accentBrass),
        metalness: 0.88,
        roughness: 0.2,
      }),
    )
    const sharedCopperMat = trackMat(
      new THREE.MeshStandardMaterial({
        color: new THREE.Color(colors.accentCopper),
        metalness: 0.84,
        roughness: 0.26,
      }),
    )
    const sharedLedBgMat = trackMat(
      new THREE.MeshStandardMaterial({
        color: new THREE.Color(colors.bgRecessed),
        metalness: 0.2,
        roughness: 0.7,
      }),
    )

    const chips = new Map<string, ChipRuntime>()
    const allHitMeshes: THREE.Object3D[] = []

    for (const item of layout.nodes) {
      const chipGroup = new THREE.Group()
      chipGroup.position.copy(item.position)
      chipGroup.userData.nodeId = item.node.id

      // Ceramic/Anodized Substrate Base
      const substrate = new THREE.Mesh(substrateGeo, sharedSubstrateMat)
      substrate.castShadow = true
      substrate.receiveShadow = true
      substrate.userData.nodeId = item.node.id
      chipGroup.add(substrate)

      // Brass perimeter I/O pins (6 front + 6 back + 4 left + 4 right)
      for (let i = 0; i < 6; i++) {
        const px = -0.62 + i * 0.248
        const pinFront = new THREE.Mesh(pinLongGeo, sharedBrassMat)
        pinFront.position.set(px, -0.055, 0.69)
        pinFront.castShadow = true
        chipGroup.add(pinFront)

        const pinBack = new THREE.Mesh(pinLongGeo, sharedBrassMat)
        pinBack.position.set(px, -0.055, -0.69)
        pinBack.castShadow = true
        chipGroup.add(pinBack)
      }
      for (let i = 0; i < 4; i++) {
        const pz = -0.39 + i * 0.26
        const pinLeft = new THREE.Mesh(pinSideGeo, sharedBrassMat)
        pinLeft.position.set(-0.92, -0.055, pz)
        chipGroup.add(pinLeft)

        const pinRight = new THREE.Mesh(pinSideGeo, sharedBrassMat)
        pinRight.position.set(0.92, -0.055, pz)
        chipGroup.add(pinRight)
      }

      // Machined Heatspreader Collar
      const collar = new THREE.Mesh(collarGeo, sharedCollarMat)
      collar.position.y = 0.18
      collar.castShadow = true
      collar.receiveShadow = true
      collar.userData.nodeId = item.node.id
      chipGroup.add(collar)

      // 4 Copper Corner Rivets on Collar
      const rivetCoords: Array<[number, number]> = [
        [-0.58, -0.4],
        [0.58, -0.4],
        [-0.58, 0.4],
        [0.58, 0.4],
      ]
      for (const [rx, rz] of rivetCoords) {
        const rivet = new THREE.Mesh(rivetGeo, sharedCopperMat)
        rivet.position.set(rx, 0.265, rz)
        chipGroup.add(rivet)
      }

      // Glowing Emissive Silicon Top Die
      const dieTex = trackTex(createChipDieTexture(colors, item.tierColor, item.node.tier))
      const baseEmissive = 0.32 + Math.max(0, Math.min(1, item.node.glow)) * 0.95
      const dieMat = trackMat(
        new THREE.MeshStandardMaterial({
          map: dieTex,
          color: new THREE.Color(colors.textPrimary),
          emissive: new THREE.Color(item.tierColor),
          emissiveMap: dieTex,
          emissiveIntensity: baseEmissive,
          metalness: 0.32,
          roughness: 0.2,
        }),
      )
      const dieMesh = new THREE.Mesh(dieGeo, dieMat)
      dieMesh.position.y = 0.27
      dieMesh.castShadow = true
      dieMesh.userData.nodeId = item.node.id
      chipGroup.add(dieMesh)

      // Front Mastery LED Bar
      const ledBg = new THREE.Mesh(ledTrackGeo, sharedLedBgMat)
      ledBg.position.set(0, 0.19, 0.545)
      chipGroup.add(ledBg)

      const masteryRatio = Math.max(0, Math.min(1, item.node.mastery))
      if (masteryRatio > 0.01) {
        const fillW = Math.max(0.08, 0.88 * masteryRatio)
        const ledFillGeo = trackGeo(new RoundedBoxGeometry(fillW, 0.048, 0.052, 2, 0.014))
        const ledColor = masteryRatio >= 0.7 ? colors.accentExec : item.tierColor
        const ledFillMat = trackMat(
          new THREE.MeshStandardMaterial({
            color: new THREE.Color(ledColor),
            emissive: new THREE.Color(ledColor),
            emissiveIntensity: 1.0,
            roughness: 0.25,
          }),
        )
        const ledFill = new THREE.Mesh(ledFillGeo, ledFillMat)
        ledFill.position.set(-0.44 + fillW * 0.5, 0.19, 0.55)
        chipGroup.add(ledFill)
      }

      // Selection / Hover Ground Ring
      const haloMat = trackMat(
        new THREE.MeshBasicMaterial({
          color: new THREE.Color(item.tierColor),
          transparent: true,
          opacity: 0,
          side: THREE.DoubleSide,
          depthWrite: false,
        }),
      )
      const haloMesh = new THREE.Mesh(haloRingGeo, haloMat)
      haloMesh.rotation.x = -Math.PI / 2
      haloMesh.position.y = -0.115
      chipGroup.add(haloMesh)

      worldRoot.add(chipGroup)

      const hitMeshes: THREE.Object3D[] = [substrate, collar, dieMesh]
      allHitMeshes.push(...hitMeshes)

      chips.set(item.node.id, {
        node: item.node,
        group: chipGroup,
        basePos: item.position.clone(),
        dieMat,
        haloMat,
        haloMesh,
        hitMeshes,
        lift: 0,
        liftVel: 0,
        scale: 1,
        scaleVel: 0,
        emissiveCurrent: baseEmissive,
      })
    }

    // -----------------------------------------------------------------------
    // 3. Glowing Curved 3D Conduits (TubeGeometry + CatmullRomCurve3) & Pulses
    // -----------------------------------------------------------------------
    const conduits: ConduitRuntime[] = []
    const pulseGeo = trackGeo(new THREE.SphereGeometry(0.072, 12, 12))
    pulseGeo.scale(1.0, 1.0, 2.0)

    const rawEdges = mapState.edges ?? []
    rawEdges.forEach((edge, idx) => {
      const fromNode = layout.nodeMap.get(edge.from)
      const toNode = layout.nodeMap.get(edge.to)
      if (!fromNode || !toNode) {
        return
      }

      const curve = buildConduitCurve(fromNode, toNode, edge)
      const isBridge = edge.kind === 'bridge'
      const isLit = edge.status === 'illuminated' || edge.illumination >= 0.4
      const conduitColor = isBridge ? colors.accentInspect : colors.accentExec
      const baseEmissive = isLit ? 0.85 : 0.28

      const tubeGeo = trackGeo(
        new THREE.TubeGeometry(curve, isBridge ? 56 : 40, isBridge ? 0.032 : 0.044, 10, false),
      )
      const tubeMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(isLit ? conduitColor : colors.metalPlatformRim),
          emissive: new THREE.Color(conduitColor),
          emissiveIntensity: baseEmissive,
          metalness: 0.35,
          roughness: 0.28,
          transparent: isBridge,
          opacity: isBridge ? 0.55 : 1,
        }),
      )
      const tubeMesh = new THREE.Mesh(tubeGeo, tubeMat)
      worldRoot.add(tubeMesh)

      let dashMat: THREE.MeshBasicMaterial | undefined
      let dashTexture: THREE.CanvasTexture | undefined
      if (isBridge) {
        dashTexture = trackTex(createBridgeDashTexture(colors))
        const dashGeo = trackGeo(new THREE.TubeGeometry(curve, 56, 0.046, 10, false))
        dashMat = trackMat(
          new THREE.MeshBasicMaterial({
            map: dashTexture,
            color: new THREE.Color(colors.accentInspectSoft),
            transparent: true,
            opacity: isLit ? 0.92 : 0.55,
            depthWrite: false,
            blending: THREE.AdditiveBlending,
          }),
        )
        const dashMesh = new THREE.Mesh(dashGeo, dashMat)
        worldRoot.add(dashMesh)
      }

      // Traveling energy pulse capsule
      const pulseMat = trackMat(
        new THREE.MeshBasicMaterial({
          color: new THREE.Color(isBridge ? colors.accentInspectSoft : colors.accentExecSoft),
          transparent: true,
          opacity: isLit ? 0.95 : 0.65,
        }),
      )
      const pulseMesh = new THREE.Mesh(pulseGeo, pulseMat)
      worldRoot.add(pulseMesh)

      conduits.push({
        edge,
        curve,
        tubeMat,
        dashMat,
        dashTexture,
        pulseMesh,
        pulseMat,
        phase: (idx * 0.29) % 1,
        baseSpeed: isBridge ? 0.22 : 0.28,
        baseEmissive,
      })
    })

    // -----------------------------------------------------------------------
    // 4. Tight Studio Camera Framing (~78-82% viewport fill) & Smooth Reset
    // -----------------------------------------------------------------------
    const stackBox = new THREE.Box3().setFromObject(worldRoot)
    const stackCenter = new THREE.Vector3()
    const stackSize = new THREE.Vector3()
    stackBox.getCenter(stackCenter)
    stackBox.getSize(stackSize)

    const defaultTarget = stackCenter.clone().add(new THREE.Vector3(0, 0.08, 0))
    const defaultCameraPos = new THREE.Vector3()

    const computeFramedCameraPos = (aspect: number, out: THREE.Vector3) => {
      const vFovRad = THREE.MathUtils.degToRad(camera.fov)
      const hFovRad = 2 * Math.atan(Math.tan(vFovRad / 2) * Math.max(0.5, aspect))

      // Account for 3/4 view projection extents + slight breathing room for floating labels
      const neededHeight = stackSize.y + 1.55
      const neededWidth = stackSize.x * 1.06 + 1.35

      const distV = neededHeight / (2 * Math.tan(vFovRad / 2))
      const distH = neededWidth / (2 * Math.tan(hFovRad / 2))
      const dist = Math.max(distV, distH) * 1.06

      const dir = new THREE.Vector3(0.42, 0.36, 0.83).normalize()
      out.copy(defaultTarget).addScaledVector(dir, dist)
    }

    computeFramedCameraPos(initialW / initialH, defaultCameraPos)
    camera.position.copy(defaultCameraPos)
    controls.target.copy(defaultTarget)
    controls.update()

    // Smooth reset-view animation state
    let resettingCamera = false
    const cancelReset = () => {
      resettingCamera = false
    }
    controls.addEventListener('start', cancelReset)

    resetCameraFnRef.current = () => {
      computeFramedCameraPos(camera.aspect, defaultCameraPos)
      resettingCamera = true
    }

    triggerBounceFnRef.current = (nodeId: string) => {
      const runtime = chips.get(nodeId)
      if (runtime) {
        runtime.liftVel -= 2.8
        runtime.scaleVel -= 1.6
      }
    }

    // -----------------------------------------------------------------------
    // 5. Raycasting for Hover, Click-Select & Double-Click Open
    // -----------------------------------------------------------------------
    const raycaster = new THREE.Raycaster()
    const pointerNdc = new THREE.Vector2()
    let isOrbitDragging = false
    let pointerDownPos: { x: number; y: number } | null = null
    let localHoveredId: string | null = null

    const findHitNodeId = (clientX: number, clientY: number): string | null => {
      const rect = renderer.domElement.getBoundingClientRect()
      if (rect.width <= 0 || rect.height <= 0) {
        return null
      }
      pointerNdc.x = ((clientX - rect.left) / rect.width) * 2 - 1
      pointerNdc.y = -((clientY - rect.top) / rect.height) * 2 + 1
      raycaster.setFromCamera(pointerNdc, camera)
      const hits = raycaster.intersectObjects(allHitMeshes, false)
      if (hits.length === 0) {
        return null
      }
      const hitId = hits[0].object.userData.nodeId
      return typeof hitId === 'string' ? hitId : null
    }

    const handlePointerDown = (e: PointerEvent) => {
      if (e.button !== 0) {
        return
      }
      pointerDownPos = { x: e.clientX, y: e.clientY }
      isOrbitDragging = false
    }

    const handlePointerMove = (e: PointerEvent) => {
      if (pointerDownPos) {
        const dx = e.clientX - pointerDownPos.x
        const dy = e.clientY - pointerDownPos.y
        if (dx * dx + dy * dy > 36) {
          isOrbitDragging = true
        }
      }
      if (isOrbitDragging) {
        renderer.domElement.style.cursor = 'grabbing'
        return
      }

      const hitId = findHitNodeId(e.clientX, e.clientY)
      renderer.domElement.style.cursor = hitId ? 'pointer' : 'grab'

      if (hitId !== localHoveredId) {
        localHoveredId = hitId
        if (hitId) {
          const hitChip = chips.get(hitId)
          if (hitChip) {
            soundEngine.playHoverChime(hitChip.node.tier, hitId)
          }
        } else {
          soundEngine.resetHoverKey()
        }
        callbacksRef.current.onHoverNode(hitId)
      }
    }

    const handlePointerUp = (e: PointerEvent) => {
      if (e.button !== 0 || !pointerDownPos) {
        return
      }
      const dx = e.clientX - pointerDownPos.x
      const dy = e.clientY - pointerDownPos.y
      const wasClick = dx * dx + dy * dy <= 36
      pointerDownPos = null
      isOrbitDragging = false

      if (wasClick) {
        const hitId = findHitNodeId(e.clientX, e.clientY)
        if (hitId) {
          const hitChip = chips.get(hitId)
          if (hitChip) {
            hitChip.liftVel -= 3.2
            hitChip.scaleVel -= 1.8
            soundEngine.playNodeClick(hitChip.node.tier, false)
          }
          callbacksRef.current.onSelectNode(hitId)
        }
      }
    }

    const handleDoubleClick = (e: MouseEvent) => {
      const hitId = findHitNodeId(e.clientX, e.clientY)
      if (hitId) {
        const hitChip = chips.get(hitId)
        if (hitChip) {
          soundEngine.playNodeClick(hitChip.node.tier, true)
        }
        callbacksRef.current.onOpenNode(hitId)
      }
    }

    const handlePointerLeave = () => {
      pointerDownPos = null
      isOrbitDragging = false
      if (localHoveredId !== null) {
        localHoveredId = null
        soundEngine.resetHoverKey()
        callbacksRef.current.onHoverNode(null)
      }
    }

    renderer.domElement.addEventListener('pointerdown', handlePointerDown)
    renderer.domElement.addEventListener('pointermove', handlePointerMove)
    renderer.domElement.addEventListener('pointerup', handlePointerUp)
    renderer.domElement.addEventListener('dblclick', handleDoubleClick)
    renderer.domElement.addEventListener('pointerleave', handlePointerLeave)

    // -----------------------------------------------------------------------
    // 6. Live ResizeObserver (Window + Draggable Splitter Support)
    // -----------------------------------------------------------------------
    let viewportW = initialW
    let viewportH = initialH

    const resizeObserver = new ResizeObserver((entries) => {
      for (const entry of entries) {
        const w = Math.max(Math.floor(entry.contentRect.width), 240)
        const h = Math.max(Math.floor(entry.contentRect.height), 200)
        if (w !== viewportW || h !== viewportH) {
          viewportW = w
          viewportH = h
          camera.aspect = w / h
          camera.updateProjectionMatrix()
          renderer.setSize(w, h)
        }
      }
    })
    resizeObserver.observe(container)

    // -----------------------------------------------------------------------
    // 7. 60fps Animation Loop (Spring Physics + Conduit Pulses + Projected Labels)
    // -----------------------------------------------------------------------
    const projVec = new THREE.Vector3()
    const pulsePos = new THREE.Vector3()
    const pulseTan = new THREE.Vector3()
    const pulseLook = new THREE.Vector3()

    let rafId = 0
    let lastTimeMs = performance.now()

    const animate = (nowMs: number) => {
      rafId = window.requestAnimationFrame(animate)

      // Guard #2: Strict dt clamp (<= 0.05s) so tab switching never destabilizes springs
      const rawDt = (nowMs - lastTimeMs) / 1000
      lastTimeMs = nowMs
      const dt = Math.min(Math.max(rawDt, 0), 0.05)

      if (resettingCamera) {
        const lerpAlpha = 1 - Math.exp(-7.5 * dt)
        camera.position.lerp(defaultCameraPos, lerpAlpha)
        controls.target.lerp(defaultTarget, lerpAlpha)
        if (
          camera.position.distanceTo(defaultCameraPos) < 0.03 &&
          controls.target.distanceTo(defaultTarget) < 0.03
        ) {
          camera.position.copy(defaultCameraPos)
          controls.target.copy(defaultTarget)
          resettingCamera = false
        }
      }

      controls.update()

      const activeHover = hoveredIdRef.current
      const activeSelected = selectedIdRef.current
      const focusNodeId = activeHover ?? activeSelected

      // Update 3D Silicon Chips with Spring Physics
      for (const [nodeId, chip] of chips.entries()) {
        const isHovered = activeHover === nodeId
        const isSelected = activeSelected === nodeId

        const targetLift = isHovered ? 0.34 : isSelected ? 0.14 : 0
        const targetScale = isHovered ? 1.09 : isSelected ? 1.03 : 1.0

        const liftForce = (targetLift - chip.lift) * SPRING_K - chip.liftVel * SPRING_D
        chip.liftVel += liftForce * dt
        chip.lift += chip.liftVel * dt

        const scaleForce = (targetScale - chip.scale) * SPRING_K - chip.scaleVel * SPRING_D
        chip.scaleVel += scaleForce * dt
        chip.scale += chip.scaleVel * dt

        chip.group.position.set(chip.basePos.x, chip.basePos.y + chip.lift, chip.basePos.z)
        const clampedScale = Math.max(0.85, Math.min(1.25, chip.scale))
        chip.group.scale.setScalar(clampedScale)

        // Subtle tactile tilt toward viewer on hover
        const targetTiltX = isHovered ? 0.07 : 0
        chip.group.rotation.x += (targetTiltX - chip.group.rotation.x) * Math.min(1, dt * 12)

        // Emissive die glow
        const baseGlow = 0.32 + Math.max(0, Math.min(1, chip.node.glow)) * 0.95
        const targetEmissive = baseGlow + (isHovered ? 0.95 : isSelected ? 0.42 : 0)
        chip.emissiveCurrent += (targetEmissive - chip.emissiveCurrent) * Math.min(1, dt * 11)
        chip.dieMat.emissiveIntensity = chip.emissiveCurrent

        // Selection / hover base ring
        const targetHaloOpacity = isHovered ? 0.85 : isSelected ? 0.55 : 0
        chip.haloMat.opacity += (targetHaloOpacity - chip.haloMat.opacity) * Math.min(1, dt * 10)
        const pulseScale = 1 + Math.sin(nowMs * 0.004) * 0.03
        chip.haloMesh.scale.setScalar(isHovered ? 1.08 * pulseScale : pulseScale)
      }

      // Update 3D Conduits & Animated Energy Pulses
      for (const conduit of conduits) {
        const isConnectedToHover =
          activeHover !== null &&
          (conduit.edge.from === activeHover || conduit.edge.to === activeHover)
        const isConnectedToSelected =
          focusNodeId !== null &&
          (conduit.edge.from === focusNodeId || conduit.edge.to === focusNodeId)

        const targetEmissive = isConnectedToHover
          ? 1.85
          : isConnectedToSelected
            ? 1.25
            : conduit.baseEmissive
        conduit.tubeMat.emissiveIntensity +=
          (targetEmissive - conduit.tubeMat.emissiveIntensity) * Math.min(1, dt * 10)

        if (conduit.dashTexture && conduit.dashMat) {
          const scrollRate = isConnectedToHover ? 1.35 : 0.45
          conduit.dashTexture.offset.x -= dt * scrollRate
          const targetDashOpacity = isConnectedToHover ? 1.0 : isConnectedToSelected ? 0.85 : 0.52
          conduit.dashMat.opacity += (targetDashOpacity - conduit.dashMat.opacity) * Math.min(1, dt * 10)
        }

        const speed = conduit.baseSpeed * (isConnectedToHover ? 2.2 : isConnectedToSelected ? 1.4 : 1)
        conduit.phase = (conduit.phase + dt * speed) % 1
        conduit.curve.getPointAt(conduit.phase, pulsePos)
        conduit.curve.getTangentAt(conduit.phase, pulseTan)
        conduit.pulseMesh.position.copy(pulsePos)
        pulseLook.copy(pulsePos).add(pulseTan)
        conduit.pulseMesh.lookAt(pulseLook)

        const pulseScale = isConnectedToHover ? 1.35 : isConnectedToSelected ? 1.12 : 0.85
        conduit.pulseMesh.scale.setScalar(pulseScale)
        conduit.pulseMat.opacity = isConnectedToHover ? 1.0 : isConnectedToSelected ? 0.88 : 0.58
      }

      renderer.render(scene, camera)

      // Guard #3: Project 3D Chip & Tier HTML Labels safely (hide z > 1, prevent overlap)
      interface ProjectedBox {
        el: HTMLDivElement
        x: number
        y: number
        w: number
        h: number
      }
      const visibleLabels: ProjectedBox[] = []

      for (const [nodeId, chip] of chips.entries()) {
        const el = chipLabelRefs.current.get(nodeId)
        if (!el) {
          continue
        }
        projVec.copy(chip.group.position)
        projVec.y += 0.62
        projVec.project(camera)

        if (projVec.z > 1 || projVec.z < -1) {
          el.style.opacity = '0'
          el.style.visibility = 'hidden'
          continue
        }

        const sx = (projVec.x * 0.5 + 0.5) * viewportW
        const sy = (-projVec.y * 0.5 + 0.5) * viewportH
        const w = el.offsetWidth || 160
        const h = el.offsetHeight || 34

        visibleLabels.push({
          el,
          x: Math.max(w * 0.5 + 10, Math.min(viewportW - w * 0.5 - 10, sx)),
          y: Math.max(h + 12, Math.min(viewportH - 14, sy)),
          w,
          h,
        })
      }

      // Fast 2-pass screen-space overlap repulsion so labels never collide at oblique angles
      visibleLabels.sort((a, b) => a.y - b.y)
      for (let pass = 0; pass < 2; pass++) {
        for (let i = 0; i < visibleLabels.length; i++) {
          for (let j = i + 1; j < visibleLabels.length; j++) {
            const a = visibleLabels[i]
            const b = visibleLabels[j]
            const dx = Math.abs(a.x - b.x)
            const dy = Math.abs(a.y - b.y)
            const minX = (a.w + b.w) * 0.5 + 8
            const minY = (a.h + b.h) * 0.5 + 6
            if (dx < minX && dy < minY) {
              const push = (minY - dy) * 0.52
              a.y = Math.max(a.h + 10, a.y - push)
              b.y = Math.min(viewportH - 12, b.y + push)
            }
          }
        }
      }

      for (const box of visibleLabels) {
        box.el.style.visibility = 'visible'
        box.el.style.opacity = '1'
        box.el.style.transform = `translate3d(${box.x.toFixed(1)}px, ${box.y.toFixed(1)}px, 0) translate(-50%, -100%)`
      }

      // Project left-flank Tier Platform labels
      for (const [tierNum, anchor] of tierAnchors.entries()) {
        const el = tierLabelRefs.current.get(tierNum)
        if (!el) {
          continue
        }
        projVec.copy(anchor).project(camera)
        if (projVec.z > 1 || projVec.z < -1) {
          el.style.opacity = '0'
          el.style.visibility = 'hidden'
          continue
        }
        const sx = (projVec.x * 0.5 + 0.5) * viewportW
        const sy = (-projVec.y * 0.5 + 0.5) * viewportH
        const tierW = el.offsetWidth || 180
        const clampedX = Math.max(tierW + 12, Math.min(viewportW - 14, sx - 10))
        const clampedY = Math.max(54, Math.min(viewportH - 52, sy))
        el.style.visibility = 'visible'
        el.style.opacity = '1'
        el.style.transform = `translate3d(${clampedX.toFixed(1)}px, ${clampedY.toFixed(1)}px, 0) translate(-100%, -50%)`
      }
    }

    rafId = window.requestAnimationFrame(animate)

    // Strict Cleanup & GPU Resource Disposal on Unmount / Theme Rebuild
    return () => {
      window.cancelAnimationFrame(rafId)
      resizeObserver.disconnect()
      controls.removeEventListener('start', cancelReset)
      controls.dispose()
      resetCameraFnRef.current = null
      triggerBounceFnRef.current = null

      renderer.domElement.removeEventListener('pointerdown', handlePointerDown)
      renderer.domElement.removeEventListener('pointermove', handlePointerMove)
      renderer.domElement.removeEventListener('pointerup', handlePointerUp)
      renderer.domElement.removeEventListener('dblclick', handleDoubleClick)
      renderer.domElement.removeEventListener('pointerleave', handlePointerLeave)

      for (const tex of disposableTextures) {
        tex.dispose()
      }
      for (const mat of disposableMaterials) {
        mat.dispose()
      }
      for (const geo of disposableGeometries) {
        geo.dispose()
      }

      scene.environment = null
      roomEnvironment.dispose()
      pmremGenerator.dispose()
      envRT.dispose()
      renderer.dispose()

      if (renderer.domElement.parentNode === container) {
        container.removeChild(renderer.domElement)
      }
    }
  }, [mapState, themeKey])

  const handleResetView = useCallback(() => {
    resetCameraFnRef.current?.()
    soundEngine.play('step_tick')
  }, [])

  // Clean Accessible 2D Fallback ONLY if WebGL Initialization Fails
  if (webglFailed) {
    return (
      <div className="atlas-fallback">
        <div className="atlas-fallback-head">
          <h2 className="section-title">Complexity Atlas (2D Fallback)</h2>
          <p className="workstation-note">
            WebGL is unavailable in this environment. Select any curriculum node below to inspect
            or enter immediately.
          </p>
        </div>
        <div className="atlas-fallback-grid">
          {(mapState?.nodes ?? []).map((node) => {
            const isSelected = selectedNodeId === node.id
            const pct = Math.round(node.mastery * 100)
            return (
              <button
                key={node.id}
                type="button"
                className={`atlas-fallback-card${isSelected ? ' atlas-fallback-card--selected' : ''}`}
                onClick={() => onSelectNode(node.id)}
                onDoubleClick={() => onOpenNode(node.id)}
              >
                <span className={`tier-pill tier-pill--${Math.max(0, Math.min(5, node.tier))}`}>
                  Tier {node.tier}
                </span>
                <strong className="atlas-fallback-title">{node.title}</strong>
                <span className="atlas-fallback-meta">
                  {node.subject.replace(/_/g, ' ')} · {pct}% mastery
                </span>
              </button>
            )
          })}
        </div>
      </div>
    )
  }

  return (
    <div className="atlas-3d-stage" aria-label="Interactive 3D Complexity Atlas">
      {/* Full-Bleed WebGL Mount */}
      <div ref={mountRef} className="atlas-3d-mount" />

      {/* Guard #3: Overflow-clipped, pointer-events: none 3D-Projected HTML Label Layer */}
      <div className="atlas-3d-labels" aria-hidden="true">
        {activeTiers.map((tierInfo) => (
          <div
            key={`tier-${tierInfo.tier}`}
            ref={(el) => {
              if (el) {
                tierLabelRefs.current.set(tierInfo.tier, el)
              } else {
                tierLabelRefs.current.delete(tierInfo.tier)
              }
            }}
            className="atlas-3d-tier-tag"
          >
            <span className={`tier-dot tier-dot--${Math.max(0, Math.min(5, tierInfo.tier))}`} />
            <span className="atlas-3d-tier-code">T{tierInfo.tier}</span>
            <span className="atlas-3d-tier-name">{tierInfo.name}</span>
          </div>
        ))}

        {(mapState?.nodes ?? []).map((node) => {
          const isHovered = hoveredNodeId === node.id
          const isSelected = selectedNodeId === node.id
          const masteryPct = Math.round(node.mastery * 100)
          const clampedTier = Math.max(0, Math.min(5, node.tier))

          return (
            <div
              key={node.id}
              ref={(el) => {
                if (el) {
                  chipLabelRefs.current.set(node.id, el)
                } else {
                  chipLabelRefs.current.delete(node.id)
                }
              }}
              className={`atlas-3d-chip-label${isHovered ? ' atlas-3d-chip-label--hovered' : ''}${isSelected ? ' atlas-3d-chip-label--selected' : ''}`}
            >
              <span className={`tier-dot tier-dot--${clampedTier}`} />
              <span className="atlas-3d-chip-title">{node.title}</span>
              <span className="atlas-3d-chip-pct">{masteryPct}%</span>
            </div>
          )
        })}
      </div>

      {/* Minimal Corner Floating Overlays */}
      <div className="atlas-overlay-top-left">
        <div className="atlas-legend-pill">
          <span className="atlas-legend-item">
            <span className="legend-line legend-line--prereq" aria-hidden="true" />
            Prerequisite
          </span>
          <span className="atlas-legend-sep" aria-hidden="true">
            ·
          </span>
          <span className="atlas-legend-item">
            <span className="legend-line legend-line--bridge" aria-hidden="true" />
            Bridge
          </span>
        </div>
      </div>

      {inspectorCollapsed && (
        <div className="atlas-overlay-top-right">
          <button
            type="button"
            className="sm-btn sm-btn--floating"
            onClick={onToggleInspector}
            title="Show Node Inspector"
          >
            ⟨ Inspector
          </button>
        </div>
      )}

      <div className="atlas-overlay-bottom-left">
        <span className="atlas-orbit-hint">
          Drag to orbit · Scroll to zoom · Click chip to inspect · Double-click to open
        </span>
      </div>

      <div className="atlas-overlay-bottom-right">
        <button
          type="button"
          className="sm-btn sm-btn--floating"
          onClick={handleResetView}
          title="Reset 3D camera framing"
        >
          ↺ Reset View
        </button>
      </div>
    </div>
  )
}
