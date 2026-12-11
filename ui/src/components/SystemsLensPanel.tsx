import { useCallback, useEffect, useMemo, useRef, useState } from 'react'
import { soundEngine } from '../audio/soundEngine'
import type { AbiConvention, SystemsLensSnapshot, ZoomLevel } from '../ipc/types'
import { BitRegisterViewer } from './visualizers/BitRegisterViewer'
import { MemoryStackGrid } from './visualizers/MemoryStackGrid'

export type InspectorTab = 'vmem' | 'frame' | 'regs' | 'big_o'

export interface SystemsLensPanelProps {
  steps: SystemsLensSnapshot[]
  stepIndex: number
  abi: AbiConvention
  themeKey: string
  expanded: boolean
  onStepChange: (nextIndex: number) => void
  onToggleExpand: () => void
}

export function SystemsLensPanel({
  steps,
  stepIndex,
  abi,
  themeKey,
  expanded,
  onStepChange,
  onToggleExpand,
}: SystemsLensPanelProps) {
  const safeIndex = Math.max(0, Math.min(steps.length - 1, stepIndex))
  const currentSnapshot: SystemsLensSnapshot | null = steps[safeIndex] ?? null
  const previousSnapshot: SystemsLensSnapshot | null = safeIndex > 0 ? steps[safeIndex - 1] : null

  const isStackVisualizer = currentSnapshot?.visualizer === 'memory_stack_grid'
  const [zoomLevel, setZoomLevel] = useState<ZoomLevel>('frame')
  const [inspectorTab, setInspectorTab] = useState<InspectorTab>('regs')
  const [selectedKey, setSelectedKey] = useState<string | null>(null)
  const [playing, setPlaying] = useState<boolean>(false)

  // Horizontal splitter between Top Viewport & Bottom Hardware Inspector
  const [topPct, setTopPct] = useState<number>(60)
  const columnRef = useRef<HTMLDivElement | null>(null)

  // Sync default zoom level & inspector tab when switching visualizer/node
  useEffect(() => {
    if (!currentSnapshot) {
      return
    }
    if (currentSnapshot.visualizer === 'memory_stack_grid') {
      setZoomLevel(currentSnapshot.zoom_level ?? 'frame')
      setInspectorTab((prev) => (prev === 'big_o' ? 'big_o' : 'frame'))
    } else {
      setInspectorTab((prev) => (prev === 'big_o' ? 'big_o' : 'regs'))
    }
  }, [currentSnapshot?.visualizer, currentSnapshot?.zoom_level])

  // Auto-playback stepper
  useEffect(() => {
    if (!playing || steps.length <= 1) {
      return
    }
    const timer = window.setInterval(() => {
      onStepChange(safeIndex + 1 >= steps.length ? 0 : safeIndex + 1)
      soundEngine.play('step_tick')
    }, 1600)
    return () => window.clearInterval(timer)
  }, [playing, safeIndex, steps.length, onStepChange])

  // Stop playback when step list shrinks to 1
  useEffect(() => {
    if (steps.length <= 1 && playing) {
      setPlaying(false)
    }
  }, [steps.length, playing])

  const handleHorizontalDragStart = useCallback((startEvent: React.PointerEvent<HTMLDivElement>) => {
    startEvent.preventDefault()
    const col = columnRef.current
    if (!col) {
      return
    }
    const rect = col.getBoundingClientRect()

    const onMove = (ev: PointerEvent) => {
      const relY = ev.clientY - rect.top
      const next = Math.max(30, Math.min(78, (relY / rect.height) * 100))
      setTopPct(next)
    }
    const onUp = () => {
      window.removeEventListener('pointermove', onMove)
      window.removeEventListener('pointerup', onUp)
    }
    window.addEventListener('pointermove', onMove)
    window.addEventListener('pointerup', onUp)
  }, [])

  const registersMap = useMemo(() => {
    if (!currentSnapshot) {
      return [] as Array<[string, string]>
    }
    if (currentSnapshot.call_stack_frames?.registers) {
      return Object.entries(currentSnapshot.call_stack_frames.registers)
    }
    if (currentSnapshot.bit_register_viewer?.registers) {
      return currentSnapshot.bit_register_viewer.registers.map((r) => [
        r.label,
        `${r.hex_value} (${r.decimal_value ?? ''})`,
      ])
    }
    return []
  }, [currentSnapshot])

  const handleStep = (next: number) => {
    setPlaying(false)
    const clamped = Math.max(0, Math.min(steps.length - 1, next))
    if (clamped !== safeIndex) {
      onStepChange(clamped)
      soundEngine.play('step_tick')
    }
  }

  return (
    <aside ref={columnRef} className="silicon-column">
      {/* Top Pane Bar */}
      <div className="sm-pane-bar">
        <div className="pane-bar-left">
          {isStackVisualizer ? (
            <div className="zoom-breadcrumbs" role="group" aria-label="3D Semantic Zoom Levels">
              <button
                type="button"
                className={`zoom-crumb${zoomLevel === 'vmem' ? ' zoom-crumb--active' : ''}`}
                onClick={() => {
                  setZoomLevel('vmem')
                  setInspectorTab('vmem')
                }}
              >
                1 VMEM
              </button>
              <button
                type="button"
                className={`zoom-crumb${zoomLevel === 'frame' ? ' zoom-crumb--active' : ''}`}
                onClick={() => {
                  setZoomLevel('frame')
                  setInspectorTab('frame')
                }}
              >
                2 FRAME
              </button>
              <button
                type="button"
                className={`zoom-crumb${zoomLevel === 'bytes' ? ' zoom-crumb--active' : ''}`}
                onClick={() => {
                  setZoomLevel('bytes')
                  setInspectorTab('frame')
                }}
              >
                3 BYTES
              </button>
            </div>
          ) : (
            <div className="pane-tab pane-tab--active">SYSTEMS LENS // BIT REGISTER</div>
          )}
        </div>

        <button
          type="button"
          className={`sm-btn sm-btn--icon${expanded ? ' sm-btn--active' : ''}`}
          title={expanded ? 'Restore Split View' : 'Expand Systems Lens Fullscreen'}
          aria-label={expanded ? 'Restore Split View' : 'Expand Systems Lens Fullscreen'}
          onClick={onToggleExpand}
        >
          ⤢
        </button>
      </div>

      {/* Top-Right Visualizer Viewport */}
      <div className="silicon-viewport-pane" style={{ height: `${topPct}%` }}>
        <div className="lens-stage-body">
          {!currentSnapshot ? (
            <div className="lens-empty">
              <p>Select an exercise to inspect its live hardware execution snapshot.</p>
            </div>
          ) : currentSnapshot.visualizer === 'memory_stack_grid' ? (
            <MemoryStackGrid
              snapshot={currentSnapshot}
              zoomLevel={zoomLevel}
              abi={abi}
              themeKey={themeKey}
              selectedKey={selectedKey}
              onSelectKey={(key) => {
                setSelectedKey(key)
                if (key.startsWith('vmem:')) setInspectorTab('vmem')
                else if (key.startsWith('slot:') || key.startsWith('frame:') || key.startsWith('byte:'))
                  setInspectorTab('frame')
              }}
              onZoomChange={(nextZoom) => {
                setZoomLevel(nextZoom)
                if (nextZoom === 'vmem') setInspectorTab('vmem')
                else setInspectorTab('frame')
              }}
            />
          ) : (
            <BitRegisterViewer
              snapshot={currentSnapshot}
              previousSnapshot={previousSnapshot}
              selectedKey={selectedKey}
              onSelectKey={(key) => {
                setSelectedKey(key)
                setInspectorTab('regs')
              }}
            />
          )}
        </div>

        {/* Step Scrubber Bar */}
        {currentSnapshot && (
          <div className="lens-scrubber-bar">
            <div className="scrubber-controls">
              <button
                type="button"
                className="sm-btn sm-btn--icon"
                disabled={safeIndex <= 0}
                title="Previous Hardware Step"
                aria-label="Previous Hardware Step"
                onClick={() => handleStep(safeIndex - 1)}
              >
                ◀
              </button>
              <button
                type="button"
                className="sm-btn sm-btn--icon"
                disabled={safeIndex >= steps.length - 1}
                title="Next Hardware Step"
                aria-label="Next Hardware Step"
                onClick={() => handleStep(safeIndex + 1)}
              >
                ▶
              </button>
              <button
                type="button"
                className={`sm-btn sm-btn--icon${playing ? ' sm-btn--active' : ''}`}
                disabled={steps.length <= 1}
                title={playing ? 'Pause Step Playback' : 'Play Step Sequence'}
                aria-label={playing ? 'Pause Step Playback' : 'Play Step Sequence'}
                onClick={() => setPlaying((p) => !p)}
              >
                {playing ? '❚❚' : '▶|'}
              </button>
            </div>

            <div className="scrubber-track-wrap">
              <input
                type="range"
                className="sm-range"
                min={0}
                max={Math.max(0, steps.length - 1)}
                step={1}
                value={safeIndex}
                disabled={steps.length <= 1}
                aria-label="Systems Lens Step Scrubber"
                onChange={(e) => handleStep(Number(e.target.value))}
              />
            </div>

            <span className="scrubber-counter">
              {safeIndex + 1}/{Math.max(1, steps.length)}
            </span>
          </div>
        )}
      </div>

      {/* Horizontal Draggable Splitter */}
      <div
        className="horiz-splitter sm-splitter"
        role="separator"
        aria-orientation="horizontal"
        aria-label="Resize Systems Lens Viewport and Hardware Inspector"
        onPointerDown={handleHorizontalDragStart}
      >
        <span className="horiz-splitter-grip" />
      </div>

      {/* Bottom-Right Synchronized Hardware Inspector */}
      <div className="hardware-inspector-pane">
        <div className="sm-pane-bar">
          <div className="inspector-tabs" role="tablist" aria-label="Hardware Inspector Views">
            <button
              type="button"
              role="tab"
              aria-selected={inspectorTab === 'vmem'}
              className={`pane-tab-btn${inspectorTab === 'vmem' ? ' pane-tab-btn--active' : ''}`}
              onClick={() => {
                setInspectorTab('vmem')
                if (isStackVisualizer) setZoomLevel('vmem')
              }}
            >
              VMEM
            </button>
            <button
              type="button"
              role="tab"
              aria-selected={inspectorTab === 'frame'}
              className={`pane-tab-btn${inspectorTab === 'frame' ? ' pane-tab-btn--active' : ''}`}
              onClick={() => {
                setInspectorTab('frame')
                if (isStackVisualizer && zoomLevel === 'vmem') setZoomLevel('frame')
              }}
            >
              FRAME
            </button>
            <button
              type="button"
              role="tab"
              aria-selected={inspectorTab === 'regs'}
              className={`pane-tab-btn${inspectorTab === 'regs' ? ' pane-tab-btn--active' : ''}`}
              onClick={() => setInspectorTab('regs')}
            >
              REGS
            </button>
            <button
              type="button"
              role="tab"
              aria-selected={inspectorTab === 'big_o'}
              className={`pane-tab-btn${inspectorTab === 'big_o' ? ' pane-tab-btn--active' : ''}`}
              onClick={() => setInspectorTab('big_o')}
            >
              BIG-O
            </button>
          </div>
        </div>

        <div className="inspector-scroll">
          {currentSnapshot && (
            <div className="inspector-callout">
              <div className="inspector-callout-title">{currentSnapshot.title}</div>
              <p className="inspector-callout-body">{currentSnapshot.annotation}</p>
              {currentSnapshot.hardware_callout && (
                <div className="inspector-hw-note">{currentSnapshot.hardware_callout}</div>
              )}
            </div>
          )}

          {inspectorTab === 'vmem' && (
            <div className="inspector-table">
              {(currentSnapshot?.process_vmem?.segments ?? []).length > 0 ? (
                currentSnapshot!.process_vmem!.segments!.map((seg) => {
                  const key = `vmem:${seg.id}`
                  return (
                    <button
                      key={seg.id}
                      type="button"
                      className={`inspector-row${selectedKey === key ? ' inspector-row--selected' : ''}`}
                      onClick={() => {
                        setSelectedKey(key)
                        if (isStackVisualizer) setZoomLevel('vmem')
                      }}
                    >
                      <span className="inspector-row-name">{seg.label}</span>
                      <span className="inspector-row-perm">{seg.permissions}</span>
                      <span className="inspector-row-addr">{seg.addr_range ?? '—'}</span>
                    </button>
                  )
                })
              ) : (
                <p className="inspector-muted">
                  This exercise inspects CPU registers directly; switch to a Stack Frames node to
                  explore the full 64-bit Virtual Memory blade tower.
                </p>
              )}
            </div>
          )}

          {inspectorTab === 'frame' && (
            <div className="inspector-table">
              {(currentSnapshot?.call_stack_frames?.frames ?? []).length > 0 ? (
                currentSnapshot!.call_stack_frames!.frames!.map((frame, fIdx) => (
                  <div key={`${frame.fn}-${fIdx}`} className="inspector-frame-group">
                    <div className="inspector-frame-head">
                      <span>{frame.fn}</span>
                      <span className="inspector-frame-status">{frame.status.replace(/_/g, ' ')}</span>
                    </div>
                    {frame.slots.map((slot) => {
                      const key = `slot:${frame.fn}:${slot.name}`
                      return (
                        <button
                          key={key}
                          type="button"
                          className={`inspector-row${selectedKey === key ? ' inspector-row--selected' : ''}${slot.changed ? ' inspector-row--changed' : ''}`}
                          onClick={() => {
                            setSelectedKey(key)
                            if (isStackVisualizer && slot.contiguous_elements?.length) {
                              setZoomLevel('bytes')
                            }
                          }}
                        >
                          <span className="inspector-row-name">
                            {slot.name} <small>({slot.type})</small>
                          </span>
                          <span className="inspector-row-val">{slot.decoded_value ?? '—'}</span>
                          <span className="inspector-row-addr">{slot.addr}</span>
                        </button>
                      )
                    })}
                  </div>
                ))
              ) : (
                <p className="inspector-muted">
                  No call-stack frame slots in this register snapshot.
                </p>
              )}
            </div>
          )}

          {inspectorTab === 'regs' && (
            <div className="inspector-table">
              {registersMap.length > 0 ? (
                registersMap.map(([regName, regVal], idx) => {
                  const key = `reg:${idx}`
                  return (
                    <button
                      key={regName}
                      type="button"
                      className={`inspector-row${selectedKey === key ? ' inspector-row--selected' : ''}`}
                      onClick={() => setSelectedKey(key)}
                    >
                      <span className="inspector-row-name">{regName}</span>
                      <span className="inspector-row-addr">{regVal}</span>
                    </button>
                  )
                })
              ) : (
                <p className="inspector-muted">No CPU register values in this snapshot.</p>
              )}
            </div>
          )}

          {inspectorTab === 'big_o' && currentSnapshot && (
            <div className="telemetry-grid">
              <div className="telemetry-cell">
                <span className="telemetry-label">Time Complexity</span>
                <span className="telemetry-value telemetry-value--exec">
                  {currentSnapshot.big_o.time}
                </span>
              </div>
              <div className="telemetry-cell">
                <span className="telemetry-label">Space Complexity</span>
                <span className="telemetry-value">{currentSnapshot.big_o.space}</span>
              </div>
              <div className="telemetry-cell">
                <span className="telemetry-label">Ops Executed</span>
                <span className="telemetry-value">
                  {currentSnapshot.big_o.ops_executed ?? '—'}
                </span>
              </div>
              <div className="telemetry-cell">
                <span className="telemetry-label">Bytes Allocated</span>
                <span className="telemetry-value">
                  {currentSnapshot.big_o.bytes_allocated !== undefined
                    ? `${currentSnapshot.big_o.bytes_allocated} B`
                    : '—'}
                </span>
              </div>
            </div>
          )}
        </div>
      </div>
    </aside>
  )
}
