import { useCallback, useEffect, useRef, useState } from 'react'
import { soundEngine } from '../audio/soundEngine'
import { instantiateExercise, RpcError, submitExercise } from '../ipc/bridge'
import {
  RPC_ERR_SANDBOX_NOT_AVAILABLE,
  type AbiConvention,
  type ExerciseSubmitResult,
  type InstantiatedExercise,
  type NodeDetail,
  type ProfileSummary,
  type RuntimeMode,
  type SystemsLensSnapshot,
} from '../ipc/types'
import { ExerciseWidget } from './ExerciseWidget'
import { MathMarkdown } from './MathMarkdown'
import { ReviewPrimerPanel } from './ReviewPrimerPanel'
import { SystemsLensPanel } from './SystemsLensPanel'

export type LeftWorkspaceTab = 'drills' | 'lesson' | 'primer'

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
  profiles: ProfileSummary[]
  profileBusy: boolean
  profileError: string | null
  onCodeFontSizeChange: (nextSize: number) => void
  onSelectProfile: (slug: string) => Promise<void>
  onCreateProfile: (displayName: string) => Promise<void>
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
  profiles,
  profileBusy,
  profileError,
  onCodeFontSizeChange,
  onSelectProfile,
  onCreateProfile,
  onNavigateNode,
  onReturnToAtlas,
  onExerciseCommitted,
}: WorkspaceViewProps) {
  const [activeTab, setActiveTab] = useState<LeftWorkspaceTab>('drills')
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

  const [leftPct, setLeftPct] = useState<number>(64)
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

  // Whenever node changes, default primer toggle & instantiate first template
  useEffect(() => {
    if (!nodeDetail) {
      return
    }
    setActiveTab('drills')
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
      const next = Math.max(38, Math.min(76, (relX / rect.width) * 100))
      setLeftPct(next)
    }
    const onUp = () => {
      window.removeEventListener('pointermove', onMove)
      window.removeEventListener('pointerup', onUp)
    }
    window.addEventListener('pointermove', onMove)
    window.addEventListener('pointerup', onUp)
  }, [])

  const activeSnapshot = lensSteps[lensStepIndex] ?? null
  const syncedCppLine = activeSnapshot?.synced_cpp_line

  const gridTemplateColumns =
    expandedSide === 'left'
      ? 'minmax(0, 1fr)'
      : expandedSide === 'right'
        ? 'minmax(0, 1fr)'
        : `minmax(0, ${leftPct}%) var(--splitter-size) minmax(340px, ${100 - leftPct}%)`

  return (
    <main
      ref={splitContainerRef}
      className="workspace-split"
      style={{ gridTemplateColumns }}
    >
      {expandedSide !== 'right' && (
        <section className="workstation-left sm-workstation-canvas">
          <div className="sm-pane-bar">
            <div className="pane-bar-left" role="tablist" aria-label="Workspace Tabs">
              <button
                type="button"
                role="tab"
                aria-selected={activeTab === 'drills'}
                className={`pane-tab-btn${activeTab === 'drills' ? ' pane-tab-btn--active' : ''}`}
                onClick={() => setActiveTab('drills')}
              >
                DRILLS
              </button>
              <button
                type="button"
                role="tab"
                aria-selected={activeTab === 'lesson'}
                className={`pane-tab-btn${activeTab === 'lesson' ? ' pane-tab-btn--active' : ''}`}
                onClick={() => setActiveTab('lesson')}
              >
                LESSON
              </button>
              <button
                type="button"
                role="tab"
                aria-selected={activeTab === 'primer'}
                className={`pane-tab-btn${activeTab === 'primer' ? ' pane-tab-btn--active' : ''}`}
                onClick={() => setActiveTab('primer')}
              >
                REVIEW PRIMER
                {nodeDetail?.review_primer_recommended && (
                  <span className="tab-dot" aria-hidden="true" />
                )}
              </button>
            </div>

            <div className="pane-bar-right">
              <div className="font-scale-controls" role="group" aria-label="Code font size">
                <button
                  type="button"
                  className="sm-btn"
                  onClick={() => onCodeFontSizeChange(Math.max(12, codeFontSize - 1))}
                  title="Decrease code font size (Ctrl+-)"
                >
                  A-
                </button>
                <span className="font-scale-val">{codeFontSize}px</span>
                <button
                  type="button"
                  className="sm-btn"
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

          <div className="pane-scroll">
            {loadingNode && (
              <p className="workstation-note">Loading node metadata from C++20 Graph Engine...</p>
            )}
            {nodeError && (
              <div className="fault-banner" role="alert">
                {nodeError}
              </div>
            )}

            {nodeDetail && activeTab === 'drills' && (
              <div className="pane-section">
                <ReviewPrimerPanel
                  node={nodeDetail}
                  mode="banner"
                  isOpen={primerBannerOpen}
                  onToggleOpen={() => setPrimerBannerOpen((o) => !o)}
                  onNavigateNode={onNavigateNode}
                />

                <ExerciseWidget
                  exercise={exercise}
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
                  profiles={profiles}
                  profileBusy={profileBusy}
                  profileError={profileError}
                  onSelectTemplate={(tid) => void loadTemplateInstance(tid)}
                  onNewSeed={() => {
                    if (activeTemplateId) {
                      void loadTemplateInstance(activeTemplateId)
                    }
                  }}
                  onSubmitResponse={(resp, grade, hintsUsed) =>
                    void handleSubmitResponse(resp, grade, hintsUsed)
                  }
                  onSelectProfile={onSelectProfile}
                  onCreateProfile={onCreateProfile}
                  onReturnToAtlas={onReturnToAtlas}
                />
              </div>
            )}

            {nodeDetail && activeTab === 'lesson' && (
              <div className="pane-section">
                <div>
                  <p className="section-kicker">
                    TIER 0{nodeDetail.tier} // {nodeDetail.subject_name.toUpperCase()}
                  </p>
                  <h2 className="section-title">{nodeDetail.title}</h2>
                </div>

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
                    <pre
                      className="cpp-ref-code"
                      style={{ fontSize: `${codeFontSize}px` }}
                    >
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

                <button
                  type="button"
                  className="sm-btn sm-btn--exec"
                  onClick={() => setActiveTab('drills')}
                >
                  Practice Interactive Drill →
                </button>
              </div>
            )}

            {nodeDetail && activeTab === 'primer' && (
              <ReviewPrimerPanel
                node={nodeDetail}
                mode="full"
                onNavigateNode={onNavigateNode}
              />
            )}
          </div>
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
