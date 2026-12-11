import { useCallback, useEffect, useRef, useState } from 'react'
import { soundEngine } from '../audio/soundEngine'
import { instantiateExercise, RpcError, submitExercise } from '../ipc/bridge'
import {
  RPC_ERR_SANDBOX_NOT_AVAILABLE,
  type AbiConvention,
  type ExerciseSubmitResult,
  type InstantiatedExercise,
  type NodeDetail,
  type RuntimeMode,
  type SystemsLensSnapshot,
} from '../ipc/types'
import { ExerciseWidget } from './ExerciseWidget'
import { MathMarkdown } from './MathMarkdown'
import { ReviewPrimerPanel } from './ReviewPrimerPanel'
import { SystemsLensPanel } from './SystemsLensPanel'

export type LeftWorkspaceTab = 'lesson' | 'practice' | 'primer'

export interface WorkspaceViewProps {
  nodeDetail: NodeDetail | null
  loadingNode: boolean
  nodeError: string | null
  runtimeMode: RuntimeMode
  cppSandboxAvailable: boolean
  abi: AbiConvention
  themeKey: string
  codeFontSize: number
  activeProfileSlug: string | null
  onCodeFontSizeChange: (nextSize: number) => void
  onOpenProfilePopover: () => void
  onNavigateNode: (nodeId: string) => void
  onReturnToAtlas: () => void
  onExerciseCommitted: () => Promise<void>
}

export function WorkspaceView({
  nodeDetail,
  loadingNode,
  nodeError,
  runtimeMode,
  cppSandboxAvailable,
  abi,
  themeKey,
  codeFontSize,
  activeProfileSlug,
  onCodeFontSizeChange,
  onOpenProfilePopover,
  onNavigateNode,
  onReturnToAtlas,
  onExerciseCommitted,
}: WorkspaceViewProps) {
  // Always open on Lesson first so learners read the concept before drilling
  const [activeTab, setActiveTab] = useState<LeftWorkspaceTab>('lesson')
  const [primerBannerOpen, setPrimerBannerOpen] = useState<boolean>(false)

  const [activeTemplateId, setActiveTemplateId] = useState<string | null>(null)
  const [exercise, setExercise] = useState<InstantiatedExercise | null>(null)
  const [loadingExercise, setLoadingExercise] = useState<boolean>(false)
  const [submitting, setSubmitting] = useState<boolean>(false)
  const [submitResult, setSubmitResult] = useState<ExerciseSubmitResult | null>(null)
  const [submitError, setSubmitError] = useState<string | null>(null)
  const [sandboxFallbackNotice, setSandboxFallbackNotice] = useState<string | null>(null)

  const [lensSteps, setLensSteps] = useState<SystemsLensSnapshot[]>([])
  const [lensStepIndex, setLensStepIndex] = useState<number>(0)

  const [leftPct, setLeftPct] = useState<number>(58)
  const [expandedSide, setExpandedSide] = useState<'none' | 'left' | 'right'>('none')
  const splitContainerRef = useRef<HTMLDivElement | null>(null)
  const exerciseStartMsRef = useRef<number>(Date.now())

  const loadTemplateInstance = useCallback(async (templateId: string) => {
    setLoadingExercise(true)
    setSubmitResult(null)
    setSubmitError(null)
    setSandboxFallbackNotice(null)
    try {
      const inst = await instantiateExercise(templateId)
      setExercise(inst)
      setActiveTemplateId(templateId)
      exerciseStartMsRef.current = Date.now()
      const initSnap = inst.initial_snapshot ?? inst.systems_lens.initial_snapshot ?? null
      setLensSteps(initSnap ? [initSnap] : [])
      setLensStepIndex(0)
    } catch (err) {
      setSubmitError(err instanceof Error ? err.message : String(err))
      setExercise(null)
      setLensSteps([])
      setLensStepIndex(0)
    } finally {
      setLoadingExercise(false)
    }
  }, [])

  // Whenever node changes, open on Lesson first & pre-load first template's Systems Lens
  useEffect(() => {
    if (!nodeDetail) {
      return
    }
    setActiveTab('lesson')
    setPrimerBannerOpen(nodeDetail.review_primer_recommended)
    const firstTemplate = nodeDetail.template_ids[0] ?? null
    if (firstTemplate) {
      void loadTemplateInstance(firstTemplate)
    } else {
      setActiveTemplateId(null)
      setExercise(null)
      setLensSteps([])
      setLensStepIndex(0)
    }
  }, [nodeDetail?.id, loadTemplateInstance])

  // Keyboard font-size shortcuts (Ctrl+= / Ctrl+- / Ctrl+0)
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      if (!e.ctrlKey && !e.metaKey) {
        return
      }
      if (e.key === '=' || e.key === '+') {
        e.preventDefault()
        onCodeFontSizeChange(Math.min(28, codeFontSize + 1))
      } else if (e.key === '-') {
        e.preventDefault()
        onCodeFontSizeChange(Math.max(12, codeFontSize - 1))
      } else if (e.key === '0') {
        e.preventDefault()
        onCodeFontSizeChange(16)
      }
    }
    window.addEventListener('keydown', onKeyDown)
    return () => window.removeEventListener('keydown', onKeyDown)
  }, [codeFontSize, onCodeFontSizeChange])

  const handleSubmitResponse = async (
    response: Record<string, unknown>,
    grade: number,
    hintsUsed: number,
  ) => {
    if (!exercise) {
      return
    }
    setSubmitting(true)
    setSubmitError(null)
    setSandboxFallbackNotice(null)
    try {
      const durationMs = Math.max(0, Date.now() - exerciseStartMsRef.current)
      const res = await submitExercise({
        template_id: exercise.template_id,
        seed: exercise.seed,
        response,
        grade,
        hints_used: hintsUsed,
        duration_ms: durationMs,
      })
      setSubmitResult(res)
      soundEngine.play(res.audio_cue)

      // Assemble full step sequence [initial_snapshot, ...reveal_steps] and animate forward
      const fullSteps: SystemsLensSnapshot[] = []
      const initSnap = res.initial_snapshot ?? exercise.initial_snapshot
      if (initSnap) {
        fullSteps.push(initSnap)
      }
      for (const step of res.reveal_steps) {
        fullSteps.push(step)
      }
      if (fullSteps.length === 0 && res.systems_lens_snapshot) {
        fullSteps.push(res.systems_lens_snapshot)
      }

      setLensSteps(fullSteps)
      setLensStepIndex(0)
      if (fullSteps.length > 1) {
        window.setTimeout(() => {
          setLensStepIndex(fullSteps.length - 1)
        }, 220)
      }

      await onExerciseCommitted()
    } catch (err) {
      if (err instanceof RpcError && err.code === RPC_ERR_SANDBOX_NOT_AVAILABLE) {
        setSandboxFallbackNotice(err.message)
      } else {
        setSubmitError(err instanceof Error ? err.message : String(err))
      }
    } finally {
      setSubmitting(false)
    }
  }

  const handleVerticalDragStart = useCallback((startEvent: React.PointerEvent<HTMLDivElement>) => {
    startEvent.preventDefault()
    const container = splitContainerRef.current
    if (!container) {
      return
    }
    const rect = container.getBoundingClientRect()
    const onMove = (ev: PointerEvent) => {
      const relX = ev.clientX - rect.left
      const next = Math.max(36, Math.min(72, (relX / rect.width) * 100))
      setLeftPct(next)
    }
    const onUp = () => {
      window.removeEventListener('pointermove', onMove)
      window.removeEventListener('pointerup', onUp)
    }
    window.addEventListener('pointermove', onMove)
    window.addEventListener('pointerup', onUp)
  }, [])

  const handleSelectTab = (tab: LeftWorkspaceTab) => {
    if (tab !== activeTab) {
      soundEngine.play('step_tick')
      setActiveTab(tab)
    }
  }

  const activeSnapshot = lensSteps[lensStepIndex] ?? null
  const syncedCppLine = activeSnapshot?.synced_cpp_line

  const gridTemplateColumns =
    expandedSide === 'left'
      ? 'minmax(0, 1fr)'
      : expandedSide === 'right'
        ? 'minmax(0, 1fr)'
        : `minmax(0, ${leftPct}%) var(--splitter-size) minmax(380px, ${100 - leftPct}%)`

  return (
    <main ref={splitContainerRef} className="workspace-split" style={{ gridTemplateColumns }}>
      {expandedSide !== 'right' && (
        <section className="workstation-left sm-workstation-canvas">
          <div className="sm-pane-bar sm-pane-bar--workspace">
            <div className="ws-segmented-tabs" role="tablist" aria-label="Workspace Sections">
              <button
                type="button"
                role="tab"
                aria-selected={activeTab === 'lesson'}
                className={`ws-seg-tab${activeTab === 'lesson' ? ' ws-seg-tab--active' : ''}`}
                onClick={() => handleSelectTab('lesson')}
              >
                Lesson
              </button>
              <button
                type="button"
                role="tab"
                aria-selected={activeTab === 'practice'}
                className={`ws-seg-tab${activeTab === 'practice' ? ' ws-seg-tab--active' : ''}`}
                onClick={() => handleSelectTab('practice')}
              >
                Practice
              </button>
              <button
                type="button"
                role="tab"
                aria-selected={activeTab === 'primer'}
                className={`ws-seg-tab${activeTab === 'primer' ? ' ws-seg-tab--active' : ''}`}
                onClick={() => handleSelectTab('primer')}
              >
                Review Primer
                {nodeDetail?.review_primer_recommended && (
                  <span className="tab-dot" aria-hidden="true" />
                )}
              </button>
            </div>

            <div className="pane-bar-right">
              <div className="font-scale-controls" role="group" aria-label="Code font size">
                <button
                  type="button"
                  className="sm-btn sm-btn--subtle"
                  onClick={() => onCodeFontSizeChange(Math.max(12, codeFontSize - 1))}
                  title="Decrease code font size (Ctrl+-)"
                >
                  A-
                </button>
                <span className="font-scale-val">{codeFontSize}px</span>
                <button
                  type="button"
                  className="sm-btn sm-btn--subtle"
                  onClick={() => onCodeFontSizeChange(Math.min(28, codeFontSize + 1))}
                  title="Increase code font size (Ctrl+=)"
                >
                  A+
                </button>
              </div>

              <button
                type="button"
                className={`sm-btn sm-btn--icon${expandedSide === 'left' ? ' sm-btn--active' : ''}`}
                title={expandedSide === 'left' ? 'Restore Split View' : 'Expand Left Pane'}
                aria-label={expandedSide === 'left' ? 'Restore Split View' : 'Expand Left Pane'}
                onClick={() => setExpandedSide((s) => (s === 'left' ? 'none' : 'left'))}
              >
                ⤢
              </button>
            </div>
          </div>

          {/* Loading & Node Error states */}
          {(loadingNode || nodeError) && (
            <div className="pane-scroll">
              {loadingNode && (
                <p className="workstation-note">Loading node metadata from C++20 Graph Engine...</p>
              )}
              {nodeError && (
                <div className="fault-banner" role="alert">
                  {nodeError}
                </div>
              )}
            </div>
          )}

          {/* Tab 1: Lesson (Default Entry View) */}
          {nodeDetail && activeTab === 'lesson' && (
            <div className="pane-scroll lesson-scroll">
              <div className="pane-section">
                <div className="lesson-hero-header">
                  <p className="section-kicker">
                    Tier {nodeDetail.tier} · {nodeDetail.subject_name}
                  </p>
                  <h2 className="lesson-hero-title">{nodeDetail.title}</h2>
                </div>

                {nodeDetail.review_primer_recommended && (
                  <ReviewPrimerPanel
                    node={nodeDetail}
                    mode="banner"
                    isOpen={primerBannerOpen}
                    onToggleOpen={() => setPrimerBannerOpen((o) => !o)}
                    onNavigateNode={onNavigateNode}
                  />
                )}

                <div className="lesson-summary-box">
                  <MathMarkdown text={nodeDetail.summary} />
                </div>

                {nodeDetail.readings_md && (
                  <div className="lesson-reading-box">
                    <MathMarkdown text={nodeDetail.readings_md} />
                  </div>
                )}

                {nodeDetail.systems_mapping && (
                  <div className="primer-card">
                    <h3 className="sub-heading">
                      Systems Mapping · {nodeDetail.systems_mapping.memory_or_cpu_layer.toUpperCase()}
                    </h3>
                    <p className="workstation-note">
                      {nodeDetail.systems_mapping.hardware_concept}
                    </p>
                  </div>
                )}

                {nodeDetail.cpp_reference && (
                  <div className="cpp-ref-card">
                    <div className="bughunt-header">
                      <span className="bughunt-filename">reference.cpp</span>
                      <span className="pane-meta">
                        C++20 · Time {nodeDetail.cpp_reference.big_o_time} · Space{' '}
                        {nodeDetail.cpp_reference.big_o_space}
                      </span>
                    </div>
                    <pre className="cpp-ref-code" style={{ fontSize: `${codeFontSize}px` }}>
                      {nodeDetail.cpp_reference.code.split('\n').map((line, idx) => (
                        <div
                          key={idx}
                          className={`cpp-ref-line${syncedCppLine === idx ? ' cpp-ref-line--synced' : ''}`}
                        >
                          <span className="bughunt-gutter-marker" aria-hidden="true">
                            {syncedCppLine === idx ? '▶' : ''}
                          </span>
                          <span className="bughunt-lineno">{idx + 1}</span>
                          <code>{line}</code>
                        </div>
                      ))}
                    </pre>
                    <p className="cpp-ref-explanation">{nodeDetail.cpp_reference.explanation}</p>
                  </div>
                )}

                {nodeDetail.real_world_examples.length > 0 && (
                  <div className="primer-card">
                    <h3 className="sub-heading">Real-World Engineering Examples</h3>
                    <ul className="primer-bullets">
                      {nodeDetail.real_world_examples.map((ex, idx) => (
                        <li key={idx}>{ex}</li>
                      ))}
                    </ul>
                  </div>
                )}

                <div className="lesson-cta-row">
                  <button
                    type="button"
                    className="sm-btn sm-btn--exec sm-btn--launch"
                    onClick={() => {
                      soundEngine.playNodeClick(nodeDetail.tier, true)
                      setActiveTab('practice')
                    }}
                  >
                    Start Practice →
                  </button>
                </div>
              </div>
            </div>
          )}

          {/* Tab 2: Practice (Full-Height Flex Layout with Docked Bottom Action Bar) */}
          {nodeDetail && activeTab === 'practice' && (
            <ExerciseWidget
              exercise={exercise}
              nodeTier={nodeDetail.tier}
              templateIds={nodeDetail.template_ids}
              activeTemplateId={activeTemplateId}
              loading={loadingExercise}
              submitting={submitting}
              submitResult={submitResult}
              submitError={submitError}
              sandboxFallbackNotice={sandboxFallbackNotice}
              runtimeMode={runtimeMode}
              cppSandboxAvailable={cppSandboxAvailable}
              syncedCppLine={syncedCppLine}
              codeFontSize={codeFontSize}
              activeProfileSlug={activeProfileSlug}
              primerBanner={
                nodeDetail.review_primer_recommended ? (
                  <ReviewPrimerPanel
                    node={nodeDetail}
                    mode="banner"
                    isOpen={primerBannerOpen}
                    onToggleOpen={() => setPrimerBannerOpen((o) => !o)}
                    onNavigateNode={onNavigateNode}
                  />
                ) : null
              }
              onSelectTemplate={(tid) => void loadTemplateInstance(tid)}
              onNewSeed={() => {
                if (activeTemplateId) {
                  soundEngine.play('step_tick')
                  void loadTemplateInstance(activeTemplateId)
                }
              }}
              onSubmitResponse={(resp, grade, hintsUsed) =>
                void handleSubmitResponse(resp, grade, hintsUsed)
              }
              onOpenProfilePopover={onOpenProfilePopover}
              onReturnToAtlas={onReturnToAtlas}
            />
          )}

          {/* Tab 3: Review Primer */}
          {nodeDetail && activeTab === 'primer' && (
            <div className="pane-scroll">
              <ReviewPrimerPanel
                node={nodeDetail}
                mode="full"
                onNavigateNode={onNavigateNode}
              />
            </div>
          )}
        </section>
      )}

      {expandedSide === 'none' && (
        <div
          className="workstation-splitter sm-splitter"
          role="separator"
          aria-orientation="vertical"
          aria-label="Resize Left Workstation and Right Systems Lens"
          onPointerDown={handleVerticalDragStart}
        >
          <span className="splitter-grip" />
        </div>
      )}

      {expandedSide !== 'left' && (
        <SystemsLensPanel
          contextKey={`${nodeDetail?.id ?? ''}:${activeTemplateId ?? ''}`}
          steps={lensSteps}
          stepIndex={lensStepIndex}
          abi={abi}
          themeKey={themeKey}
          expanded={expandedSide === 'right'}
          onStepChange={setLensStepIndex}
          onToggleExpand={() => setExpandedSide((s) => (s === 'right' ? 'none' : 'right'))}
        />
      )}
    </main>
  )
}
