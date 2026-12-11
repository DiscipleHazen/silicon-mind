import { useEffect, useMemo, useRef, useState } from 'react'
import * as THREE from 'three'
import type {
  AbiConvention,
  CallStackFrame,
  StackFrameSlot,
  SystemsLensSnapshot,
  VmemSegment,
  ZoomLevel,
} from '../../ipc/types'
import { readSiliconThemeColors, type SiliconThemeColors } from '../../styles/themeTokens'

export interface MemoryStackGridProps {
  snapshot: SystemsLensSnapshot
  zoomLevel: ZoomLevel
  abi: AbiConvention
  themeKey: string
  selectedKey: string | null
  onSelectKey: (key: string) => void
  onZoomChange: (zoom: ZoomLevel) => void
}

interface BladeDescriptor {
  key: string
  title: string
  subtitle: string
  badge: string
  y: number
  width: number
  height: number
  depth: number
  accentColor: string
  surfaceColor: string
  active: boolean
  changed: boolean
  fault: boolean
  zoomTarget?: ZoomLevel
}

const DEFAULT_SEGMENTS: VmemSegment[] = [
  { id: 'kernel', label: 'Kernel Space', permissions: 'Ring 0', addr_range: '0xFFFF8000+' },
  { id: 'stack', label: 'Call Stack', permissions: 'RW-', growth_direction: 'down', addr_range: '0x7FFFFFFFDDA0', active: true, slide_out: true },
  { id: 'mmap', label: 'Shared Libs / mmap', permissions: 'Varies', addr_range: '0x7F0000000000' },
  { id: 'heap', label: 'Heap', permissions: 'RW-', growth_direction: 'up', addr_range: '0x555555570000' },
  { id: 'bss', label: '.bss / .data', permissions: 'RW-', addr_range: '0x555555558000' },
  { id: 'rodata', label: '.rodata', permissions: 'R--', addr_range: '0x555555556000' },
  { id: 'text', label: '.text', permissions: 'R-X', addr_range: '0x555555555140', active: true },
  { id: 'null_guard', label: 'NULL / Guard', permissions: '---', addr_range: '0x000000000000' },
]

function segmentColors(
  segId: VmemSegment['id'],
  colors: SiliconThemeColors,
): { accent: string; surface: string } {
  switch (segId) {
    case 'kernel':
      return { accent: colors.segKernel, surface: colors.segKernelSurface }
    case 'stack':
      return { accent: colors.segStack, surface: colors.segStackSurface }
    case 'mmap':
      return { accent: colors.segMmap, surface: colors.segMmapSurface }
    case 'heap':
      return { accent: colors.segHeap, surface: colors.segHeapSurface }
    case 'bss':
    case 'data':
    case 'rodata':
      return { accent: colors.segStatic, surface: colors.segStaticSurface }
    case 'text':
      return { accent: colors.segText, surface: colors.segTextSurface }
    case 'null_guard':
      return { accent: colors.segGuard, surface: colors.segGuardSurface }
  }
}

function buildRoundedExtrudeGeometry(
  width: number,
  height: number,
  depth: number,
  radius: number,
): THREE.ExtrudeGeometry {
  const hw = width / 2
  const hh = height / 2
  const r = Math.min(radius, hw * 0.25, hh * 0.25)

  const shape = new THREE.Shape()
  shape.moveTo(-hw + r, -hh)
  shape.lineTo(hw - r, -hh)
  shape.quadraticCurveTo(hw, -hh, hw, -hh + r)
  shape.lineTo(hw, hh - r)
  shape.quadraticCurveTo(hw, hh, hw - r, hh)
  shape.lineTo(-hw + r, hh)
  shape.quadraticCurveTo(-hw, hh, -hw, hh - r)
  shape.lineTo(-hw, -hh + r)
  shape.quadraticCurveTo(-hw, -hh, -hw + r, -hh)

  const geom = new THREE.ExtrudeGeometry(shape, {
    depth,
    bevelEnabled: true,
    bevelThickness: 0.045,
    bevelSize: 0.035,
    bevelSegments: 2,
  })
  geom.translate(0, 0, -depth / 2)
  return geom
}

function createBladeLabelTexture(
  blade: BladeDescriptor,
  colors: SiliconThemeColors,
): THREE.CanvasTexture {
  const canvas = document.createElement('canvas')
  canvas.width = 512
  canvas.height = 128
  const ctx = canvas.getContext('2d')

  if (ctx) {
    // Base machined plate face
    ctx.fillStyle = blade.surfaceColor
    ctx.fillRect(0, 0, canvas.width, canvas.height)

    // Left silkscreen accent rail
    ctx.fillStyle = blade.fault ? colors.accentFault : blade.accentColor
    ctx.fillRect(0, 0, 14, canvas.height)

    // Inner hairline frame strictly inside the face
    ctx.strokeStyle = blade.active || blade.changed ? blade.accentColor : colors.borderControl
    ctx.lineWidth = blade.active || blade.changed ? 4 : 2
    ctx.strokeRect(4, 4, canvas.width - 8, canvas.height - 8)

    // Encapsulated Title (padded safely away from edges)
    ctx.fillStyle = colors.textPrimary
    ctx.font = 'bold 28px "JetBrains Mono", Consolas, monospace'
    ctx.textBaseline = 'middle'
    const clippedTitle = blade.title.length > 24 ? `${blade.title.slice(0, 22)}..` : blade.title
    ctx.fillText(clippedTitle, 28, 44)

    // Subtitle / Address
    ctx.fillStyle = colors.textSecondary
    ctx.font = '20px "JetBrains Mono", Consolas, monospace'
    const clippedSub =
      blade.subtitle.length > 34 ? `${blade.subtitle.slice(0, 32)}..` : blade.subtitle
    ctx.fillText(clippedSub, 28, 88)

    // Right-side encapsulated badge
    if (blade.badge) {
      ctx.font = 'bold 20px "JetBrains Mono", Consolas, monospace'
      const badgeWidth = Math.min(130, Math.max(76, ctx.measureText(blade.badge).width + 22))
      const bx = canvas.width - badgeWidth - 18
      const by = 22
      ctx.fillStyle = colors.bgRecessed
      ctx.fillRect(bx, by, badgeWidth, 34)
      ctx.strokeStyle = blade.fault ? colors.accentFault : blade.accentColor
      ctx.lineWidth = 2
      ctx.strokeRect(bx, by, badgeWidth, 34)
      ctx.fillStyle = blade.fault ? colors.accentFaultSoft : blade.accentColor
      ctx.textAlign = 'center'
      ctx.fillText(blade.badge, bx + badgeWidth / 2, by + 18)
      ctx.textAlign = 'left'
    }
  }

  const texture = new THREE.CanvasTexture(canvas)
  texture.colorSpace = THREE.SRGBColorSpace
  texture.needsUpdate = true
  return texture
}

function buildBlades(
  snapshot: SystemsLensSnapshot,
  zoomLevel: ZoomLevel,
  abi: AbiConvention,
  selectedKey: string | null,
  colors: SiliconThemeColors,
): BladeDescriptor[] {
  const blades: BladeDescriptor[] = []

  if (zoomLevel === 'vmem') {
    const segs = snapshot.process_vmem?.segments ?? DEFAULT_SEGMENTS
    const spacing = 0.72
    const startY = ((segs.length - 1) * spacing) / 2
    segs.forEach((seg, idx) => {
      const palette = segmentColors(seg.id, colors)
      const key = `vmem:${seg.id}`
      blades.push({
        key,
        title: seg.label,
        subtitle: seg.addr_range ?? seg.summary ?? '',
        badge: seg.permissions,
        y: startY - idx * spacing,
        width: 3.4,
        height: 0.56,
        depth: 0.92,
        accentColor: palette.accent,
        surfaceColor: palette.surface,
        active: Boolean(seg.active) || Boolean(seg.slide_out) || selectedKey === key,
        changed: Boolean(seg.slide_out),
        fault: seg.id === 'null_guard',
        zoomTarget: seg.id === 'stack' ? 'frame' : undefined,
      })
    })
    return blades
  }

  const frames: CallStackFrame[] = snapshot.call_stack_frames?.frames ?? []

  if (zoomLevel === 'bytes') {
    // Pick the first slot with contiguous_elements, or selected slot, or first local slot
    let targetSlot: StackFrameSlot | null = null
    for (const f of frames) {
      for (const s of f.slots) {
        if (selectedKey === `slot:${f.fn}:${s.name}`) {
          targetSlot = s
          break
        }
        if (!targetSlot && s.contiguous_elements && s.contiguous_elements.length > 0) {
          targetSlot = s
        }
      }
    }
    if (!targetSlot && frames.length > 0 && frames[frames.length - 1].slots.length > 0) {
      targetSlot = frames[frames.length - 1].slots[0]
    }

    if (targetSlot?.contiguous_elements && targetSlot.contiguous_elements.length > 0) {
      const elems = targetSlot.contiguous_elements
      const spacing = 0.88
      const startY = ((elems.length - 1) * spacing) / 2
      elems.forEach((el, idx) => {
        const key = `byte:${el.index}`
        blades.push({
          key,
          title: `${targetSlot!.name.replace(/\[\d+\]/, '')}[${el.index}] = ${el.decoded_value}`,
          subtitle: `${el.addr} · LE: ${el.raw_bytes_le}`,
          badge: `+${el.index * 4}B`,
          y: startY - idx * spacing,
          width: 3.6,
          height: 0.68,
          depth: 0.95,
          accentColor: el.changed ? colors.accentExec : colors.accentInspect,
          surfaceColor: el.changed ? colors.accentExecSurface : colors.accentInspectSurface,
          active: Boolean(el.changed) || selectedKey === key,
          changed: Boolean(el.changed),
          fault: el.decoded_value.toLowerCase().includes('stale'),
        })
      })
      return blades
    }

    if (targetSlot) {
      const rawBytes = (targetSlot.raw_bytes_le ?? '00 00 00 00').split(/\s+/).filter(Boolean)
      const spacing = 0.72
      const startY = ((rawBytes.length - 1) * spacing) / 2
      rawBytes.forEach((hexByte, idx) => {
        const key = `byte:${idx}`
        blades.push({
          key,
          title: `${targetSlot!.name} · Byte +${idx} (0x${hexByte})`,
          subtitle: `Little-Endian Lane ${idx} of ${targetSlot!.size_bytes}B`,
          badge: `0x${hexByte}`,
          y: startY - idx * spacing,
          width: 3.5,
          height: 0.56,
          depth: 0.88,
          accentColor: targetSlot!.changed ? colors.accentExec : colors.accentInspect,
          surfaceColor: targetSlot!.changed ? colors.accentExecSurface : colors.accentInspectSurface,
          active: selectedKey === key || idx === 0,
          changed: Boolean(targetSlot!.changed),
          fault: false,
        })
      })
      return blades
    }
  }

  // Zoom Level 2: FRAME (Call Stack Frame Anatomy)
  const items: Array<Omit<BladeDescriptor, 'y'>> = []
  frames.forEach((frame, fIdx) => {
    const isFreed = frame.status === 'freed_unzeroed'
    const isActive = frame.status === 'active_running'
    const frameAccent = isFreed
      ? colors.accentFault
      : isActive
        ? colors.accentExec
        : colors.accentInspect
    const frameSurface = isFreed
      ? colors.segGuardSurface
      : isActive
        ? colors.accentExecSurface
        : colors.accentInspectSurface

    items.push({
      key: `frame:${fIdx}:ret`,
      title: `${frame.fn} · Return Addr`,
      subtitle: `${frame.return_addr ?? '0x555555555188'} -> ${frame.return_target_fn ?? 'caller'}`,
      badge: '8B RET',
      width: 3.55,
      height: 0.54,
      depth: 0.9,
      accentColor: frameAccent,
      surfaceColor: frameSurface,
      active: selectedKey === `frame:${fIdx}:ret` || isActive,
      changed: false,
      fault: isFreed,
    })

    if (frame.saved_rbp) {
      items.push({
        key: `frame:${fIdx}:rbp`,
        title: `Saved Old RBP`,
        subtitle: `Links -> ${frame.saved_rbp} (Frame Chain)`,
        badge: '8B RBP',
        width: 3.55,
        height: 0.52,
        depth: 0.9,
        accentColor: colors.accentInspect,
        surfaceColor: colors.accentInspectSurface,
        active: selectedKey === `frame:${fIdx}:rbp`,
        changed: false,
        fault: isFreed,
      })
    }

    if (abi === 'win64' && (frame.shadow_space_bytes || isActive)) {
      items.push({
        key: `frame:${fIdx}:shadow`,
        title: `Win64 Shadow Space`,
        subtitle: `32-byte home area (RCX, RDX, R8, R9)`,
        badge: '32B ABI',
        width: 3.55,
        height: 0.48,
        depth: 0.84,
        accentColor: colors.segStatic,
        surfaceColor: colors.segStaticSurface,
        active: selectedKey === `frame:${fIdx}:shadow`,
        changed: false,
        fault: false,
      })
    }

    frame.slots.forEach((slot) => {
      const slotKey = `slot:${frame.fn}:${slot.name}`
      const isDangling = Boolean(
        slot.decoded_value?.toUpperCase().includes('DANGLING') ||
          slot.decoded_value?.toUpperCase().includes('STALE') ||
          isFreed,
      )
      items.push({
        key: slotKey,
        title: `${slot.name}: ${slot.type}`,
        subtitle: `${slot.offset_expr ?? slot.addr} = ${slot.decoded_value ?? ''}`,
        badge: `${slot.size_bytes}B`,
        width: 3.55,
        height: 0.6,
        depth: 0.96,
        accentColor: isDangling
          ? colors.accentFault
          : slot.changed
            ? colors.accentExec
            : colors.segStack,
        surfaceColor: isDangling
          ? colors.segGuardSurface
          : slot.changed
            ? colors.accentExecSurface
            : colors.segStackSurface,
        active: Boolean(slot.selected) || Boolean(slot.changed) || selectedKey === slotKey,
        changed: Boolean(slot.changed),
        fault: isDangling,
        zoomTarget: 'bytes',
      })
    })

    if (frame.alignment_padding_bytes && frame.alignment_padding_bytes > 0) {
      items.push({
        key: `frame:${fIdx}:pad`,
        title: `16-Byte Alignment Padding`,
        subtitle: `Keeps RSP aligned before CALL (${frame.rsp_addr ?? 'RSP'})`,
        badge: `${frame.alignment_padding_bytes}B PAD`,
        width: 3.55,
        height: 0.44,
        depth: 0.8,
        accentColor: colors.segMmap,
        surfaceColor: colors.segMmapSurface,
        active: selectedKey === `frame:${fIdx}:pad`,
        changed: false,
        fault: false,
      })
    }
  })

  const spacing = 0.68
  const startY = ((items.length - 1) * spacing) / 2
  return items.map((item, idx) => ({
    ...item,
    y: startY - idx * spacing,
  }))
}

export function MemoryStackGrid({
  snapshot,
  zoomLevel,
  abi,
  themeKey,
  selectedKey,
  onSelectKey,
  onZoomChange,
}: MemoryStackGridProps) {
  const mountRef = useRef<HTMLDivElement | null>(null)
  const [webglFailed, setWebglFailed] = useState<boolean>(false)

  const selectedKeyRef = useRef<string | null>(selectedKey)
  selectedKeyRef.current = selectedKey
  const onSelectKeyRef = useRef(onSelectKey)
  onSelectKeyRef.current = onSelectKey
  const onZoomChangeRef = useRef(onZoomChange)
  onZoomChangeRef.current = onZoomChange

  const lifecycleStage = snapshot.call_stack_frames?.lifecycle_stage ?? 'active'

  const fallbackBlades = useMemo(() => {
    if (typeof window === 'undefined') {
      return []
    }
    const colors = readSiliconThemeColors()
    return buildBlades(snapshot, zoomLevel, abi, selectedKey, colors)
  }, [snapshot, zoomLevel, abi, selectedKey, themeKey])

  useEffect(() => {
    const container = mountRef.current
    if (!container) {
      return
    }

    const colors = readSiliconThemeColors()
    const blades = buildBlades(snapshot, zoomLevel, abi, selectedKeyRef.current, colors)

    let renderer: THREE.WebGLRenderer
    try {
      renderer = new THREE.WebGLRenderer({ antialias: true, alpha: false, powerPreference: 'high-performance' })
    } catch {
      setWebglFailed(true)
      return
    }

    setWebglFailed(false)
    renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2))
    const initW = Math.max(240, container.clientWidth)
    const initH = Math.max(220, container.clientHeight)
    renderer.setSize(initW, initH, false)
    renderer.domElement.className = 'silicon-3d-canvas'
    container.innerHTML = ''
    container.appendChild(renderer.domElement)

    const scene = new THREE.Scene()
    scene.background = new THREE.Color(colors.bgViewport3d)

    const camera = new THREE.PerspectiveCamera(36, initW / initH, 0.1, 100)
    const towerHeight = Math.max(4.5, blades.length * 0.72)
    let cameraDist = Math.max(6.8, towerHeight * 1.48)
    let yaw = -0.34
    let pitch = 0.24

    // Disposable tracking for strict WebGL lifecycle hygiene
    const geometries: THREE.BufferGeometry[] = []
    const materials: THREE.Material[] = []
    const textures: THREE.Texture[] = []

    const trackGeo = <T extends THREE.BufferGeometry>(g: T): T => {
      geometries.push(g)
      return g
    }
    const trackMat = <T extends THREE.Material>(m: T): T => {
      materials.push(m)
      return m
    }
    const trackTex = <T extends THREE.Texture>(t: T): T => {
      textures.push(t)
      return t
    }

    // Studio Hardware Lighting
    const ambient = new THREE.AmbientLight(colors.textPrimary, 0.9)
    scene.add(ambient)
    const keyLight = new THREE.DirectionalLight(colors.textPrimary, 1.35)
    keyLight.position.set(5, 8, 7)
    scene.add(keyLight)
    const rimLight = new THREE.DirectionalLight(colors.accentInspect, 0.55)
    rimLight.position.set(-6, -3, 4)
    scene.add(rimLight)

    // Subtle chassis grid base
    const grid = new THREE.GridHelper(12, 16, new THREE.Color(colors.borderControl), new THREE.Color(colors.borderHairline))
    grid.position.y = -towerHeight / 2 - 0.85
    scene.add(grid)
    trackGeo(grid.geometry)
    if (Array.isArray(grid.material)) {
      grid.material.forEach(trackMat)
    } else {
      trackMat(grid.material)
    }

    // Build Volumetric 3D Extruded Hardware Blades
    const interactiveMeshes: THREE.Mesh[] = []
    const bladeGroups: Array<{
      group: THREE.Group
      desc: BladeDescriptor
      currentZ: number
      targetZ: number
    }> = []

    blades.forEach((desc) => {
      const group = new THREE.Group()
      group.position.set(zoomLevel === 'vmem' ? -0.45 : 0, desc.y, 0)

      const bodyGeo = trackGeo(buildRoundedExtrudeGeometry(desc.width, desc.height, desc.depth, 0.06))
      const bodyMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(desc.surfaceColor),
          metalness: 0.42,
          roughness: 0.48,
        }),
      )
      const bodyMesh = new THREE.Mesh(bodyGeo, bodyMat)
      bodyMesh.userData = { bladeKey: desc.key, zoomTarget: desc.zoomTarget }
      group.add(bodyMesh)
      interactiveMeshes.push(bodyMesh)

      // Crisp metallic wireframe edge trim
      const edgesGeo = trackGeo(new THREE.EdgesGeometry(bodyGeo, 25))
      const edgeMat = trackMat(
        new THREE.LineBasicMaterial({
          color: new THREE.Color(
            desc.fault ? colors.accentFault : desc.active || desc.changed ? desc.accentColor : colors.borderControl,
          ),
        }),
      )
      const edgeLines = new THREE.LineSegments(edgesGeo, edgeMat)
      group.add(edgeLines)

      // Encapsulated Front Bevel Silkscreen Decal
      const decalTex = trackTex(createBladeLabelTexture(desc, colors))
      const decalGeo = trackGeo(new THREE.PlaneGeometry(desc.width - 0.14, desc.height - 0.08))
      const decalMat = trackMat(
        new THREE.MeshBasicMaterial({
          map: decalTex,
          polygonOffset: true,
          polygonOffsetFactor: -1,
        }),
      )
      const decalMesh = new THREE.Mesh(decalGeo, decalMat)
      decalMesh.position.z = desc.depth / 2 + 0.048
      decalMesh.userData = { bladeKey: desc.key, zoomTarget: desc.zoomTarget }
      group.add(decalMesh)
      interactiveMeshes.push(decalMesh)

      scene.add(group)
      const initialSlide = desc.active || desc.changed ? 0.42 : 0
      group.position.z = initialSlide
      bladeGroups.push({
        group,
        desc,
        currentZ: initialSlide,
        targetZ: initialSlide,
      })
    })

    // In 1 VMEM mode, render sculpted 3D CPU Die beside the memory tower + 3D pointer arcs
    if (zoomLevel === 'vmem') {
      const cpuGeo = trackGeo(buildRoundedExtrudeGeometry(1.5, 1.85, 0.42, 0.08))
      const cpuMat = trackMat(
        new THREE.MeshStandardMaterial({
          color: new THREE.Color(colors.bgElevated),
          metalness: 0.55,
          roughness: 0.35,
        }),
      )
      const cpuMesh = new THREE.Mesh(cpuGeo, cpuMat)
      cpuMesh.position.set(2.55, 0.35, 0.15)
      scene.add(cpuMesh)

      const cpuDesc: BladeDescriptor = {
        key: 'cpu:die',
        title: 'x86-64 CPU DIE',
        subtitle: `RIP / RBP / RSP / RAX`,
        badge: abi === 'win64' ? 'WIN64' : 'SYSV',
        y: 0.35,
        width: 1.5,
        height: 1.85,
        depth: 0.42,
        accentColor: colors.accentInspect,
        surfaceColor: colors.bgElevated,
        active: true,
        changed: false,
        fault: false,
      }
      const cpuTex = trackTex(createBladeLabelTexture(cpuDesc, colors))
      const cpuFaceGeo = trackGeo(new THREE.PlaneGeometry(1.38, 1.7))
      const cpuFaceMat = trackMat(new THREE.MeshBasicMaterial({ map: cpuTex }))
      const cpuFace = new THREE.Mesh(cpuFaceGeo, cpuFaceMat)
      cpuFace.position.set(2.55, 0.35, 0.41)
      scene.add(cpuFace)

      // Pointer arcs (e.g., Stack -> .text or Stack -> Heap)
      const arcs = snapshot.process_vmem?.pointer_arcs ?? []
      arcs.forEach((arc) => {
        const fromBlade = blades.find((b) => b.key === `vmem:${arc.from_segment}`)
        const toBlade = blades.find((b) => b.key === `vmem:${arc.to_segment}`)
        if (!fromBlade || !toBlade) {
          return
        }
        const curve = new THREE.QuadraticBezierCurve3(
          new THREE.Vector3(-2.15, fromBlade.y, 0.35),
          new THREE.Vector3(-3.3, (fromBlade.y + toBlade.y) * 0.5, 0.75),
          new THREE.Vector3(-2.15, toBlade.y, 0.35),
        )
        const tubeGeo = trackGeo(new THREE.TubeGeometry(curve, 24, 0.032, 8, false))
        const tubeMat = trackMat(
          new THREE.MeshStandardMaterial({
            color: new THREE.Color(arc.dangling ? colors.accentFault : colors.accentInspect),
            metalness: 0.3,
            roughness: 0.4,
          }),
        )
        scene.add(new THREE.Mesh(tubeGeo, tubeMat))
      })
    }

    // In 2 FRAME mode, draw curved 3D Frame-Pointer Chain arc connecting Saved Old RBP up to caller frame
    if (zoomLevel === 'frame' && blades.length >= 3) {
      const rbpBlades = blades.filter((b) => b.key.endsWith(':rbp'))
      if (rbpBlades.length >= 2) {
        const callerRbp = rbpBlades[0]
        const childRbp = rbpBlades[rbpBlades.length - 1]
        const curve = new THREE.QuadraticBezierCurve3(
          new THREE.Vector3(-1.8, childRbp.y, 0.25),
          new THREE.Vector3(-2.85, (callerRbp.y + childRbp.y) * 0.5, 0.65),
          new THREE.Vector3(-1.8, callerRbp.y, 0.25),
        )
        const tubeGeo = trackGeo(new THREE.TubeGeometry(curve, 24, 0.032, 8, false))
        const tubeMat = trackMat(
          new THREE.MeshStandardMaterial({
            color: new THREE.Color(colors.accentInspect),
            metalness: 0.3,
            roughness: 0.4,
          }),
        )
        scene.add(new THREE.Mesh(tubeGeo, tubeMat))
      }
    }

    // Pointer Orbit + Click-to-Slide Raycasting
    const raycaster = new THREE.Raycaster()
    const pointerNdc = new THREE.Vector2()
    let dragging = false
    let moved = false
    let prevX = 0
    let prevY = 0

    const onPointerDown = (e: PointerEvent) => {
      dragging = true
      moved = false
      prevX = e.clientX
      prevY = e.clientY
      renderer.domElement.setPointerCapture(e.pointerId)
    }

    const onPointerMove = (e: PointerEvent) => {
      if (!dragging) {
        return
      }
      const dx = e.clientX - prevX
      const dy = e.clientY - prevY
      if (Math.hypot(dx, dy) > 3) {
        moved = true
      }
      prevX = e.clientX
      prevY = e.clientY
      yaw = Math.max(-1.25, Math.min(1.25, yaw - dx * 0.007))
      pitch = Math.max(-0.55, Math.min(0.75, pitch + dy * 0.006))
    }

    const onPointerUp = (e: PointerEvent) => {
      if (dragging && renderer.domElement.hasPointerCapture(e.pointerId)) {
        renderer.domElement.releasePointerCapture(e.pointerId)
      }
      dragging = false

      if (!moved) {
        const rect = renderer.domElement.getBoundingClientRect()
        pointerNdc.x = ((e.clientX - rect.left) / rect.width) * 2 - 1
        pointerNdc.y = -((e.clientY - rect.top) / rect.height) * 2 + 1
        raycaster.setFromCamera(pointerNdc, camera)
        const hits = raycaster.intersectObjects(interactiveMeshes, false)
        if (hits.length > 0) {
          const hitKey = hits[0].object.userData.bladeKey as string | undefined
          if (hitKey) {
            onSelectKeyRef.current(hitKey)
          }
        }
      }
    }

    const onDoubleClick = (e: MouseEvent) => {
      const rect = renderer.domElement.getBoundingClientRect()
      pointerNdc.x = ((e.clientX - rect.left) / rect.width) * 2 - 1
      pointerNdc.y = -((e.clientY - rect.top) / rect.height) * 2 + 1
      raycaster.setFromCamera(pointerNdc, camera)
      const hits = raycaster.intersectObjects(interactiveMeshes, false)
      if (hits.length > 0) {
        const target = hits[0].object.userData.zoomTarget as ZoomLevel | undefined
        if (target) {
          onZoomChangeRef.current(target)
        }
      }
    }

    const onWheel = (e: WheelEvent) => {
      e.preventDefault()
      cameraDist = Math.max(4.5, Math.min(14, cameraDist + e.deltaY * 0.005))
    }

    renderer.domElement.addEventListener('pointerdown', onPointerDown)
    renderer.domElement.addEventListener('pointermove', onPointerMove)
    renderer.domElement.addEventListener('pointerup', onPointerUp)
    renderer.domElement.addEventListener('dblclick', onDoubleClick)
    renderer.domElement.addEventListener('wheel', onWheel, { passive: false })

    // ResizeObserver for smooth splitter dragging and fullscreen expand
    const resizeObserver = new ResizeObserver((entries) => {
      for (const entry of entries) {
        const w = Math.max(200, Math.floor(entry.contentRect.width))
        const h = Math.max(180, Math.floor(entry.contentRect.height))
        camera.aspect = w / h
        camera.updateProjectionMatrix()
        renderer.setSize(w, h, false)
      }
    })
    resizeObserver.observe(container)

    let rafId = 0
    const animate = () => {
      rafId = window.requestAnimationFrame(animate)

      const curSel = selectedKeyRef.current
      for (const item of bladeGroups) {
        item.targetZ =
          curSel === item.desc.key
            ? 0.68
            : item.desc.active || item.desc.changed
              ? 0.34
              : 0
        item.currentZ += (item.targetZ - item.currentZ) * 0.14
        item.group.position.z = item.currentZ
      }

      camera.position.x = Math.sin(yaw) * Math.cos(pitch) * cameraDist
      camera.position.y = Math.sin(pitch) * cameraDist
      camera.position.z = Math.cos(yaw) * Math.cos(pitch) * cameraDist
      camera.lookAt(0, 0, 0)

      renderer.render(scene, camera)
    }
    animate()

    return () => {
      window.cancelAnimationFrame(rafId)
      resizeObserver.disconnect()
      renderer.domElement.removeEventListener('pointerdown', onPointerDown)
      renderer.domElement.removeEventListener('pointermove', onPointerMove)
      renderer.domElement.removeEventListener('pointerup', onPointerUp)
      renderer.domElement.removeEventListener('dblclick', onDoubleClick)
      renderer.domElement.removeEventListener('wheel', onWheel)

      for (const t of textures) t.dispose()
      for (const m of materials) m.dispose()
      for (const g of geometries) g.dispose()
      renderer.dispose()
      if (renderer.domElement.parentNode === container) {
        container.removeChild(renderer.domElement)
      }
    }
  }, [snapshot, zoomLevel, abi, themeKey])

  return (
    <div className="stack-3d-wrap">
      {zoomLevel === 'frame' && (
        <div className="lifecycle-strip" aria-label="Call Stack Lifecycle Stage">
          <span className={`lifecycle-pill${lifecycleStage === 'prologue' ? ' lifecycle-pill--active' : ''}`}>
            1. Prologue
          </span>
          <span className="lifecycle-sep" aria-hidden="true">→</span>
          <span className={`lifecycle-pill${lifecycleStage === 'active' ? ' lifecycle-pill--active' : ''}`}>
            2. Active
          </span>
          <span className="lifecycle-sep" aria-hidden="true">→</span>
          <span className={`lifecycle-pill${lifecycleStage === 'epilogue' ? ' lifecycle-pill--active' : ''}`}>
            3. Epilogue (O(1) Unzeroed)
          </span>
          <span className="lifecycle-abi-tag">
            {abi === 'win64' ? 'Win64 ABI (+32B Shadow)' : 'System V AMD64'}
          </span>
        </div>
      )}

      {!webglFailed ? (
        <div className="silicon-3d-stage">
          <div ref={mountRef} className="silicon-3d-mount" />
          <div className="silicon-3d-hint">
            Drag to orbit · Scroll to zoom · Click blade to slide out · Double-click to zoom in
          </div>
        </div>
      ) : (
        <div className="stack-fallback-list" role="list">
          {fallbackBlades.map((blade) => (
            <button
              key={blade.key}
              type="button"
              className={`stack-fallback-blade${selectedKey === blade.key ? ' stack-fallback-blade--selected' : ''}${blade.fault ? ' stack-fallback-blade--fault' : ''}${blade.changed ? ' stack-fallback-blade--changed' : ''}`}
              onClick={() => onSelectKey(blade.key)}
            >
              <span className="stack-fallback-title">{blade.title}</span>
              <span className="stack-fallback-sub">{blade.subtitle}</span>
              <span className="stack-fallback-badge">{blade.badge}</span>
            </button>
          ))}
        </div>
      )}
    </div>
  )
}
