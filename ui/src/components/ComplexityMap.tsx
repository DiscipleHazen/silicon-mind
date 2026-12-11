import { useCallback, useMemo, useRef, useState } from 'react'
import { soundEngine } from '../audio/soundEngine'
import type { EvaluatedNode, MapState } from '../ipc/types'
import { AtlasScene3D } from './AtlasScene3D'

export interface ComplexityMapProps {
  mapState: MapState | null
  themeKey: string
  onOpenNode: (nodeId: string) => void
}

const DEFAULT_INSPECTOR_WIDTH = 380
const MIN_INSPECTOR_WIDTH = 300
const MAX_INSPECTOR_WIDTH = 560
const MIN_ATLAS_CANVAS_WIDTH = 320

function lensTag(primaryLens: string | null): string {
  switch (primaryLens) {
    case 'bit_register_viewer':
      return 'Bits & Registers'
    case 'memory_stack_grid':
      return 'VMEM & Stack'
    case 'cpu_pipeline_asm':
      return 'CPU & Assembly'
    case 'big_o_plotter':
      return 'Big-O Plotter'
    case 'graph_tree_canvas':
      return 'Graph & Tree'
    case 'math_vector_plane':
      return 'Vector Plane'
    default:
      return 'Systems Lens'
  }
}

function tierColorVar(tier: number): string {
  const clamped = Math.max(0, Math.min(5, Math.round(tier)))
  return `var(--tier-${clamped})`
}

function formatSubjectName(subjectSlug: string): string {
  return subjectSlug
    .split('_')
    .map((part) => (part.length > 0 ? part[0].toUpperCase() + part.slice(1) : part))
    .join(' ')
}

export function ComplexityMap({ mapState, themeKey, onOpenNode }: ComplexityMapProps) {
  const [selectedNodeId, setSelectedNodeId] = useState<string | null>(null)
  const [hoveredNodeId, setHoveredNodeId] = useState<string | null>(null)
  const [inspectorWidth, setInspectorWidth] = useState<number>(DEFAULT_INSPECTOR_WIDTH)
  const [inspectorCollapsed, setInspectorCollapsed] = useState<boolean>(false)
  const shellRef = useRef<HTMLDivElement | null>(null)

  const effectiveSelectedNodeId = useMemo(() => {
    if (!mapState || mapState.nodes.length === 0) {
      return null
    }
    if (selectedNodeId && mapState.nodes.some((n) => n.id === selectedNodeId)) {
      return selectedNodeId
    }
    return mapState.next_recommended_node_id ?? mapState.nodes[0].id
  }, [mapState, selectedNodeId])

  const inspectedNode: EvaluatedNode | null = useMemo(() => {
    if (!mapState || mapState.nodes.length === 0) {
      return null
    }
    const targetId = hoveredNodeId ?? effectiveSelectedNodeId
    if (targetId) {
      const found = mapState.nodes.find((n) => n.id === targetId)
      if (found) {
        return found
      }
    }
    return mapState.nodes[0]
  }, [mapState, hoveredNodeId, effectiveSelectedNodeId])

  const handleSplitterDragStart = useCallback((startEvent: React.PointerEvent<HTMLDivElement>) => {
    startEvent.preventDefault()
    const shell = shellRef.current
    if (!shell) {
      return
    }
    const rect = shell.getBoundingClientRect()
    const onMove = (ev: PointerEvent) => {
      const maxAllowed = Math.min(
        MAX_INSPECTOR_WIDTH,
        Math.max(MIN_INSPECTOR_WIDTH, rect.width - MIN_ATLAS_CANVAS_WIDTH),
      )
      const rawWidth = rect.right - ev.clientX
      const clamped = Math.max(MIN_INSPECTOR_WIDTH, Math.min(maxAllowed, Math.round(rawWidth)))
      setInspectorWidth(clamped)
    }
    const onUp = () => {
      window.removeEventListener('pointermove', onMove)
      window.removeEventListener('pointerup', onUp)
    }
    window.addEventListener('pointermove', onMove)
    window.addEventListener('pointerup', onUp)
  }, [])

  const gridTemplateColumns = inspectorCollapsed
    ? 'minmax(0, 1fr)'
    : `minmax(0, 1fr) var(--splitter-size) ${inspectorWidth}px`

  const handleSelectFromScene = useCallback((nodeId: string) => {
    setSelectedNodeId(nodeId)
    setInspectorCollapsed(false)
  }, [])

  return (
    <div ref={shellRef} className="atlas-shell" style={{ gridTemplateColumns }}>
      {/* Left / Center: Full-Bleed Interactive 3D Complexity Atlas */}
      <section className="atlas-viewport-pane">
        <AtlasScene3D
          mapState={mapState}
          themeKey={themeKey}
          selectedNodeId={effectiveSelectedNodeId}
          hoveredNodeId={hoveredNodeId}
          inspectorCollapsed={inspectorCollapsed}
          onHoverNode={setHoveredNodeId}
          onSelectNode={handleSelectFromScene}
          onOpenNode={onOpenNode}
          onToggleInspector={() => setInspectorCollapsed((v) => !v)}
        />
      </section>

      {/* Draggable Vertical Splitter */}
      {!inspectorCollapsed && (
        <div
          className="workstation-splitter sm-splitter"
          role="separator"
          aria-orientation="vertical"
          aria-label="Resize Node Inspector"
          aria-valuemin={MIN_INSPECTOR_WIDTH}
          aria-valuemax={MAX_INSPECTOR_WIDTH}
          aria-valuenow={inspectorWidth}
          onPointerDown={handleSplitterDragStart}
          title="Drag to resize Inspector"
        >
          <span className="splitter-grip" aria-hidden="true" />
        </div>
      )}

      {/* Right Docked, Resizable, Overflow-Proof Node Inspector */}
      {!inspectorCollapsed && (
        <aside className="atlas-inspector" aria-label="Node Inspector">
          <div className="atlas-inspector-header">
            <h2 className="atlas-inspector-heading">Node Inspector</h2>
            <button
              type="button"
              className="sm-btn sm-btn--subtle"
              onClick={() => setInspectorCollapsed(true)}
              title="Collapse Inspector"
              aria-label="Collapse Node Inspector"
            >
              Hide ⟩
            </button>
          </div>

          <div className="pane-scroll atlas-inspector-scroll">
            {inspectedNode ? (
              <div className="inspector-focus-card">
                <div className="inspector-node-kicker">
                  <span
                    className={`tier-dot tier-dot--${Math.max(0, Math.min(5, inspectedNode.tier))}`}
                    aria-hidden="true"
                  />
                  <span style={{ color: tierColorVar(inspectedNode.tier) }}>
                    Tier {inspectedNode.tier}
                  </span>
                  <span className="inspector-kicker-sep" aria-hidden="true">
                    ·
                  </span>
                  <span className="inspector-subject-label">
                    {formatSubjectName(inspectedNode.subject)}
                  </span>
                </div>

                <h3 className="inspector-node-title">{inspectedNode.title}</h3>

                <div className="telemetry-grid">
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Mastery</span>
                    <span className="telemetry-value telemetry-value--exec">
                      {Math.round(inspectedNode.mastery * 100)}%
                    </span>
                  </div>
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Systems Lens</span>
                    <span className="telemetry-value">{lensTag(inspectedNode.primary_lens)}</span>
                  </div>
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Access</span>
                    <span className="telemetry-value">Open Access</span>
                  </div>
                  <div className="telemetry-cell">
                    <span className="telemetry-label">Attempts</span>
                    <span className="telemetry-value">
                      {inspectedNode.correct_attempts} / {inspectedNode.attempts}
                    </span>
                  </div>
                </div>

                {inspectedNode.review_primer_recommended && (
                  <div className="primer-notice">
                    <strong>Review Primer Available:</strong> Prerequisite mastery is below 70%, so
                    a concise recap and deep links will be ready inside the lesson.
                  </div>
                )}

                <button
                  type="button"
                  className="sm-btn sm-btn--exec sm-btn--launch"
                  onClick={() => {
                    soundEngine.playNodeClick(inspectedNode.tier, true)
                    onOpenNode(inspectedNode.id)
                  }}
                >
                  Open Lesson →
                </button>
              </div>
            ) : (
              <p className="workstation-note">Loading curriculum nodes from C++20 Core...</p>
            )}

            <div className="pane-section">
              <h3 className="inspector-list-heading">Curriculum Nodes</h3>
              <div className="atlas-node-list">
                {(mapState?.nodes ?? []).map((node) => {
                  const isSelected = effectiveSelectedNodeId === node.id
                  const isHovered = hoveredNodeId === node.id
                  const pct = Math.round(node.mastery * 100)
                  return (
                    <button
                      key={node.id}
                      type="button"
                      className={`atlas-list-btn${isSelected ? ' atlas-list-btn--selected' : ''}${isHovered ? ' atlas-list-btn--hovered' : ''}`}
                      onMouseEnter={() => {
                        setHoveredNodeId(node.id)
                        soundEngine.playHoverChime(node.tier, node.id)
                      }}
                      onMouseLeave={() => {
                        setHoveredNodeId(null)
                        soundEngine.resetHoverKey()
                      }}
                      onClick={() => {
                        setSelectedNodeId(node.id)
                        soundEngine.playNodeClick(node.tier, false)
                      }}
                      onDoubleClick={() => {
                        soundEngine.playNodeClick(node.tier, true)
                        onOpenNode(node.id)
                      }}
                    >
                      <span
                        className="atlas-list-dot"
                        style={{ backgroundColor: tierColorVar(node.tier) }}
                        aria-hidden="true"
                      />
                      <span className="atlas-list-title">{node.title}</span>
                      <span className="atlas-list-pct">{pct}%</span>
                    </button>
                  )
                })}
              </div>
            </div>
          </div>
        </aside>
      )}
    </div>
  )
}
