import { useMemo, useState } from 'react'
import type { EvaluatedEdge, EvaluatedNode, MapState, ProfileSummary } from '../ipc/types'
import { ProfileBar } from './ProfileBar'

export interface ComplexityMapProps {
  mapState: MapState | null
  profiles: ProfileSummary[]
  activeProfileSlug: string | null
  profileBusy: boolean
  profileError: string | null
  onSelectProfile: (slug: string) => Promise<void>
  onCreateProfile: (displayName: string) => Promise<void>
  onOpenNode: (nodeId: string) => void
}

interface NodeCoords {
  x: number
  y: number
}

// Deterministic, balanced 1200x620 vertical-slice atlas coordinates grouped by Tier band
// Tier 4 (Theory & Information) at top -> Tier 2 (Silicon & Hardware) in middle -> Tier 1 (Mathematical Bedrock) at bottom
const NODE_LAYOUT: Record<string, NodeCoords> = {
  'cs_theory_algorithms.backtracking_complexity': { x: 600, y: 118 },
  'digital_logic.bitwise_basics': { x: 300, y: 312 },
  'computer_systems.stack_frames': { x: 855, y: 312 },
  'discrete_math.multiplication_rule': { x: 300, y: 504 },
  'discrete_math.permutations_intro': { x: 855, y: 504 },
}

const NODE_WIDTH = 286
const NODE_HEIGHT = 104

const TIER_BANDS = [
  { tier: 4, code: 'T4', name: 'Theory & Information', y: 42, h: 152 },
  { tier: 2, code: 'T2', name: 'Silicon & Hardware', y: 236, h: 152 },
  { tier: 1, code: 'T1', name: 'Mathematical Bedrock', y: 430, h: 152 },
] as const

function lensTag(primaryLens: string | null): string {
  switch (primaryLens) {
    case 'bit_register_viewer':
      return 'BITS / REGS'
    case 'memory_stack_grid':
      return 'VMEM / STACK'
    case 'cpu_pipeline_asm':
      return 'CPU / ASM'
    case 'big_o_plotter':
      return 'BIG-O'
    case 'graph_tree_canvas':
      return 'GRAPH'
    case 'math_vector_plane':
      return 'VECTOR'
    default:
      return 'SYSTEMS LENS'
  }
}

function tierColorVar(tier: number): string {
  const clamped = Math.max(0, Math.min(5, Math.round(tier)))
  return `var(--tier-${clamped})`
}

function edgePathGeometry(from: NodeCoords, to: NodeCoords, kind: 'prerequisite' | 'bridge') {
  const dx = to.x - from.x
  const dy = to.y - from.y
  const dist = Math.hypot(dx, dy) || 1

  // Anchor slightly outside card centers toward target
  const startPadX = Math.abs(dx) > Math.abs(dy) ? Math.sign(dx) * (NODE_WIDTH * 0.5 + 4) : 0
  const startPadY = Math.abs(dx) > Math.abs(dy) ? 0 : Math.sign(dy) * (NODE_HEIGHT * 0.5 + 4)
  const endPadX = Math.abs(dx) > Math.abs(dy) ? -Math.sign(dx) * (NODE_WIDTH * 0.5 + 8) : 0
  const endPadY = Math.abs(dx) > Math.abs(dy) ? 0 : -Math.sign(dy) * (NODE_HEIGHT * 0.5 + 8)

  const x1 = from.x + startPadX
  const y1 = from.y + startPadY
  const x2 = to.x + endPadX
  const y2 = to.y + endPadY

  if (kind === 'bridge') {
    const midX = (x1 + x2) * 0.5
    const midY = (y1 + y2) * 0.5
    const nx = -(y2 - y1) / dist
    const ny = (x2 - x1) / dist
    const curveOffset = Math.abs(dx) < 30 ? 58 : -34
    const cx = midX + nx * curveOffset
    const cy = midY + ny * curveOffset
    return {
      d: `M ${x1.toFixed(1)} ${y1.toFixed(1)} Q ${cx.toFixed(1)} ${cy.toFixed(1)} ${x2.toFixed(1)} ${y2.toFixed(1)}`,
      labelX: 0.25 * x1 + 0.5 * cx + 0.25 * x2,
      labelY: 0.25 * y1 + 0.5 * cy + 0.25 * y2,
    }
  }

  return {
    d: `M ${x1.toFixed(1)} ${y1.toFixed(1)} L ${x2.toFixed(1)} ${y2.toFixed(1)}`,
    labelX: (x1 + x2) * 0.5,
    labelY: (y1 + y2) * 0.5 - 10,
  }
}

export function ComplexityMap({
  mapState,
  profiles,
  activeProfileSlug,
  profileBusy,
  profileError,
  onSelectProfile,
  onCreateProfile,
  onOpenNode,
}: ComplexityMapProps) {
  const [hoveredNodeId, setHoveredNodeId] = useState<string | null>(null)
  const [hoveredEdgeKey, setHoveredEdgeKey] = useState<string | null>(null)

  const nodePositions = useMemo(() => {
    const positions = new Map<string, NodeCoords>()
    if (!mapState) {
      return positions
    }
    mapState.nodes.forEach((node, idx) => {
      const preset = NODE_LAYOUT[node.id]
      if (preset) {
        positions.set(node.id, preset)
      } else {
        positions.set(node.id, {
          x: 240 + (idx % 3) * 340,
          y: 120 + Math.floor(idx / 3) * 190,
        })
      }
    })
    return positions
  }, [mapState])

  const selectedPreviewNode: EvaluatedNode | null = useMemo(() => {
    if (!mapState || mapState.nodes.length === 0) {
      return null
    }
    if (hoveredNodeId) {
      return mapState.nodes.find((n) => n.id === hoveredNodeId) ?? null
    }
    if (mapState.next_recommended_node_id) {
      return mapState.nodes.find((n) => n.id === mapState.next_recommended_node_id) ?? mapState.nodes[0]
    }
    return mapState.nodes[0]
  }, [mapState, hoveredNodeId])

  const overallPct = Math.round((mapState?.summary.overall_mastery ?? 0) * 100)
  const recommendedId = mapState?.next_recommended_node_id ?? mapState?.nodes[0]?.id ?? null

  return (
    <div className="atlas-shell sm-workstation-canvas">
      <section className="atlas-top-strip">
        <ProfileBar
          profiles={profiles}
          activeSlug={activeProfileSlug}
          busy={profileBusy}
          errorMessage={profileError}
          onSelectProfile={onSelectProfile}
          onCreateProfile={onCreateProfile}
        />

        <div className="atlas-metrics-strip">
          <div className="atlas-metric">
            <span className="atlas-metric-label">OVERALL MASTERY</span>
            <div className="atlas-metric-row">
              <span className="atlas-metric-value atlas-metric-value--exec">{overallPct}%</span>
              <div className="mastery-bar-track" aria-hidden="true">
                <div className="mastery-bar-fill" style={{ width: `${overallPct}%` }} />
              </div>
            </div>
          </div>

          <div className="atlas-metric">
            <span className="atlas-metric-label">ILLUMINATED NODES</span>
            <span className="atlas-metric-value">
              {mapState?.summary.practiced_nodes ?? 0} / {mapState?.summary.total_nodes ?? 5}
            </span>
          </div>

          <div className="atlas-metric">
            <span className="atlas-metric-label">FSRS-6 DUE</span>
            <span className="atlas-metric-value">
              {mapState?.summary.total_due_cards ?? 0} cards
            </span>
          </div>

          {recommendedId && (
            <button
              type="button"
              className="sm-btn sm-btn--exec"
              onClick={() => onOpenNode(recommendedId)}
            >
              Start Recommended Node →
            </button>
          )}
        </div>
      </section>

      <div className="atlas-main-grid">
        <div className="atlas-graph-pane">
          <div className="sm-pane-bar">
            <div className="pane-bar-left">
              <div className="pane-tab pane-tab--active">COMPLEXITY HIERARCHY ATLAS</div>
              <span className="pane-meta">
                Open-Access Non-Linear Graph · Click Any Node to Enter Immediately
              </span>
            </div>

            <div className="atlas-legend">
              <span className="atlas-legend-item">
                <span className="legend-line legend-line--prereq" aria-hidden="true" />
                Prerequisite
              </span>
              <span className="atlas-legend-item">
                <span className="legend-line legend-line--bridge" aria-hidden="true" />
                Cross-Tier Bridge
              </span>
            </div>
          </div>

          <div className="atlas-canvas-scroll">
            <svg
              className="atlas-svg"
              viewBox="0 0 1200 620"
              role="img"
              aria-label="Silicon Mind 5-Node Complexity Map"
            >
              <defs>
                <marker
                  id="arrow-prereq-dim"
                  viewBox="0 0 10 10"
                  refX="8"
                  refY="5"
                  markerWidth="6"
                  markerHeight="6"
                  orient="auto-start-reverse"
                >
                  <path d="M 0 1 L 10 5 L 0 9 z" className="atlas-marker-dim" />
                </marker>
                <marker
                  id="arrow-prereq-lit"
                  viewBox="0 0 10 10"
                  refX="8"
                  refY="5"
                  markerWidth="6"
                  markerHeight="6"
                  orient="auto-start-reverse"
                >
                  <path d="M 0 1 L 10 5 L 0 9 z" className="atlas-marker-exec" />
                </marker>
                <marker
                  id="arrow-bridge-lit"
                  viewBox="0 0 10 10"
                  refX="8"
                  refY="5"
                  markerWidth="6"
                  markerHeight="6"
                  orient="auto-start-reverse"
                >
                  <path d="M 0 1 L 10 5 L 0 9 z" className="atlas-marker-inspect" />
                </marker>
              </defs>

              {/* Tier Stratification Bands */}
              {TIER_BANDS.map((band) => {
                const tierInfo = mapState?.tiers.find((t) => t.tier === band.tier)
                const tierPct = Math.round((tierInfo?.illumination ?? 0) * 100)
                return (
                  <g key={band.code}>
                    <rect
                      x="24"
                      y={band.y}
                      width="1152"
                      height={band.h}
                      rx="3"
                      className="atlas-tier-band"
                    />
                    <rect
                      x="24"
                      y={band.y}
                      width="4"
                      height={band.h}
                      style={{ fill: tierColorVar(band.tier) }}
                    />
                    <text x="42" y={band.y + 24} className="atlas-tier-kicker" style={{ fill: tierColorVar(band.tier) }}>
                      {band.code} // {band.name.toUpperCase()}
                    </text>
                    <text x="1160" y={band.y + 24} textAnchor="end" className="atlas-tier-pct">
                      ILLUMINATION {tierPct}%
                    </text>
                  </g>
                )
              })}

              {/* Edges (Prerequisites & Cross-Tier Bridges) */}
              {(mapState?.edges ?? []).map((edge: EvaluatedEdge) => {
                const from = nodePositions.get(edge.from)
                const to = nodePositions.get(edge.to)
                if (!from || !to) {
                  return null
                }
                const edgeKey = `${edge.from}->${edge.to}:${edge.kind}`
                const geom = edgePathGeometry(from, to, edge.kind)
                const isConnectedToHover =
                  hoveredNodeId === edge.from ||
                  hoveredNodeId === edge.to ||
                  hoveredEdgeKey === edgeKey
                const isLit = edge.status === 'illuminated' || edge.illumination >= 0.4
                const isBridge = edge.kind === 'bridge'

                const strokeClass = isBridge
                  ? isLit || isConnectedToHover
                    ? 'atlas-edge atlas-edge--bridge-lit'
                    : 'atlas-edge atlas-edge--bridge'
                  : isLit || isConnectedToHover
                    ? 'atlas-edge atlas-edge--prereq-lit'
                    : 'atlas-edge atlas-edge--prereq'

                const markerEnd = isBridge
                  ? 'url(#arrow-bridge-lit)'
                  : isLit || isConnectedToHover
                    ? 'url(#arrow-prereq-lit)'
                    : 'url(#arrow-prereq-dim)'

                return (
                  <g
                    key={edgeKey}
                    className="atlas-edge-group"
                    onMouseEnter={() => setHoveredEdgeKey(edgeKey)}
                    onMouseLeave={() => setHoveredEdgeKey(null)}
                  >
                    <path d={geom.d} className="atlas-edge-hit" />
                    <path d={geom.d} className={strokeClass} markerEnd={markerEnd} />
                    {isConnectedToHover && edge.relation && (
                      <g transform={`translate(${geom.labelX.toFixed(1)}, ${geom.labelY.toFixed(1)})`}>
                        <rect
                          x="-150"
                          y="-14"
                          width="300"
                          height="24"
                          rx="2"
                          className="atlas-edge-pill"
                        />
                        <text x="0" y="2" textAnchor="middle" className="atlas-edge-pill-text">
                          {edge.relation.length > 44
                            ? `${edge.relation.slice(0, 42)}…`
                            : edge.relation}
                        </text>
                      </g>
                    )}
                  </g>
                )
              })}

              {/* 5 Interactive Open-Access Curriculum Nodes */}
              {(mapState?.nodes ?? []).map((node: EvaluatedNode) => {
                const pos = nodePositions.get(node.id)
                if (!pos) {
                  return null
                }
                const x = pos.x - NODE_WIDTH / 2
                const y = pos.y - NODE_HEIGHT / 2
                const masteryPct = Math.round(node.mastery * 100)
                const isIlluminated = node.glow > 0.05
                const isMastered = node.mastery >= 0.7
                const isHovered = hoveredNodeId === node.id
                const accent = tierColorVar(node.tier)

                return (
                  <g
                    key={node.id}
                    transform={`translate(${x.toFixed(1)}, ${y.toFixed(1)})`}
                    className={`atlas-node${isHovered ? ' atlas-node--hovered' : ''}${isIlluminated ? ' atlas-node--lit' : ''}`}
                    role="button"
                    tabIndex={0}
                    aria-label={`${node.title}, Tier ${node.tier}, Mastery ${masteryPct}%`}
                    onMouseEnter={() => setHoveredNodeId(node.id)}
                    onMouseLeave={() => setHoveredNodeId(null)}
                    onClick={() => onOpenNode(node.id)}
                    onKeyDown={(e) => {
                      if (e.key === 'Enter' || e.key === ' ') {
                        e.preventDefault()
                        onOpenNode(node.id)
                      }
                    }}
                  >
                    {/* Crisp Illuminated Outer Frame when mastery > 0 */}
                    {isIlluminated && (
                      <rect
                        x="-3"
                        y="-3"
                        width={NODE_WIDTH + 6}
                        height={NODE_HEIGHT + 6}
                        rx="3"
                        className="atlas-node-halo"
                        style={{
                          stroke: accent,
                          opacity: Math.max(0.28, Math.min(1, node.glow)),
                        }}
                      />
                    )}

                    {/* Node Plate */}
                    <rect
                      x="0"
                      y="0"
                      width={NODE_WIDTH}
                      height={NODE_HEIGHT}
                      rx="3"
                      className="atlas-node-rect"
                      style={isHovered ? { stroke: accent } : undefined}
                    />

                    {/* Tier Left Accent Rail */}
                    <rect
                      x="0"
                      y="0"
                      width="5"
                      height={NODE_HEIGHT}
                      rx="2"
                      style={{ fill: accent }}
                    />

                    {/* Header Row: Tier + Lens Tag + Primer Badge */}
                    <text x="16" y="22" className="atlas-node-meta" style={{ fill: accent }}>
                      T{node.tier} · {lensTag(node.primary_lens)}
                    </text>

                    {node.review_primer_recommended && (
                      <g transform={`translate(${NODE_WIDTH - 78}, 9)`}>
                        <rect x="0" y="0" width="66" height="18" rx="2" className="atlas-primer-chip" />
                        <text x="33" y="13" textAnchor="middle" className="atlas-primer-chip-text">
                          PRIMER
                        </text>
                      </g>
                    )}

                    {/* Title */}
                    <text x="16" y="47" className="atlas-node-title">
                      {node.title.length > 31 ? `${node.title.slice(0, 29)}…` : node.title}
                    </text>

                    {/* Subject & Status */}
                    <text x="16" y="67" className="atlas-node-sub">
                      {node.subject.replace(/_/g, ' ')}
                      {node.attempts > 0 ? ` · ${node.correct_attempts}/${node.attempts} solved` : ' · Open Access'}
                    </text>

                    {/* Mastery Track + Readout */}
                    <rect
                      x="16"
                      y="82"
                      width={NODE_WIDTH - 80}
                      height="6"
                      rx="2"
                      className="atlas-node-bar-bg"
                    />
                    <rect
                      x="16"
                      y="82"
                      width={Math.max(0, ((NODE_WIDTH - 80) * masteryPct) / 100)}
                      height="6"
                      rx="2"
                      style={{ fill: isMastered ? 'var(--accent-exec)' : accent }}
                    />
                    <text
                      x={NODE_WIDTH - 14}
                      y="89"
                      textAnchor="end"
                      className="atlas-node-pct"
                      style={{ fill: isIlluminated ? accent : 'var(--text-muted)' }}
                    >
                      {masteryPct}%
                    </text>
                  </g>
                )
              })}
            </svg>
          </div>
        </div>

        {/* Right Docked Atlas Node Inspector */}
        <aside className="atlas-inspector">
          <div className="sm-pane-bar">
            <div className="pane-tab pane-tab--active">NODE INSPECTOR</div>
            <span className="pane-meta">Hover or Click Node</span>
          </div>

          <div className="pane-scroll">
            {selectedPreviewNode ? (
              <div className="pane-section">
                <p
                  className="section-kicker"
                  style={{ color: tierColorVar(selectedPreviewNode.tier) }}
                >
                  TIER 0{selectedPreviewNode.tier} // {selectedPreviewNode.subject.toUpperCase()}
                </p>
                <h2 className="section-title">{selectedPreviewNode.title}</h2>

                <div className="telemetry-grid">
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Mastery</span>
                    <span className="telemetry-value telemetry-value--exec">
                      {Math.round(selectedPreviewNode.mastery * 100)}%
                    </span>
                  </div>
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Systems Lens</span>
                    <span className="telemetry-value">
                      {lensTag(selectedPreviewNode.primary_lens)}
                    </span>
                  </div>
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Access Mode</span>
                    <span className="telemetry-value">Open (Immediate)</span>
                  </div>
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Attempts</span>
                    <span className="telemetry-value">
                      {selectedPreviewNode.correct_attempts} / {selectedPreviewNode.attempts}
                    </span>
                  </div>
                </div>

                {selectedPreviewNode.review_primer_recommended && (
                  <div className="primer-notice">
                    <strong>Review Primer Recommended:</strong> Prerequisite mastery is below 70%,
                    so a concise recap &amp; prerequisite links will be highlighted inside the
                    workspace. Entry is never locked.
                  </div>
                )}

                <button
                  type="button"
                  className="sm-btn sm-btn--exec sm-btn--wide"
                  onClick={() => onOpenNode(selectedPreviewNode.id)}
                >
                  Open {selectedPreviewNode.title} →
                </button>
              </div>
            ) : (
              <p className="workstation-note">
                Connecting to C++20 Graph Engine to load the 5 vertical-slice nodes...
              </p>
            )}

            <div className="pane-section">
              <p className="section-kicker">ALL 5 STARTER NODES (NON-LINEAR)</p>
              <div className="atlas-node-list">
                {(mapState?.nodes ?? []).map((n) => (
                  <button
                    key={n.id}
                    type="button"
                    className={`atlas-list-btn${hoveredNodeId === n.id ? ' atlas-list-btn--active' : ''}`}
                    onMouseEnter={() => setHoveredNodeId(n.id)}
                    onMouseLeave={() => setHoveredNodeId(null)}
                    onClick={() => onOpenNode(n.id)}
                  >
                    <span
                      className="atlas-list-dot"
                      style={{ backgroundColor: tierColorVar(n.tier) }}
                      aria-hidden="true"
                    />
                    <span className="atlas-list-title">{n.title}</span>
                    <span className="atlas-list-pct">{Math.round(n.mastery * 100)}%</span>
                  </button>
                ))}
              </div>
            </div>
          </div>
        </aside>
      </div>
    </div>
  )
}
