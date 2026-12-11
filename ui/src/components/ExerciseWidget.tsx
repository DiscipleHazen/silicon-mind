import { useEffect, useState, type ReactNode } from 'react'
import { soundEngine } from '../audio/soundEngine'
import type {
  BugHuntPayload,
  ExerciseSubmitResult,
  InstantiatedExercise,
  McqOption,
  McqPayload,
  RuntimeMode,
} from '../ipc/types'
import { MathMarkdown } from './MathMarkdown'

export interface ExerciseWidgetProps {
  exercise: InstantiatedExercise | null
  nodeTier: number
  templateIds: string[]
  activeTemplateId: string | null
  loading: boolean
  submitting: boolean
  submitResult: ExerciseSubmitResult | null
  submitError: string | null
  sandboxFallbackNotice: string | null
  runtimeMode: RuntimeMode
  cppSandboxAvailable: boolean
  syncedCppLine: number | undefined
  codeFontSize: number
  activeProfileSlug: string | null
  primerBanner?: ReactNode
  onSelectTemplate: (templateId: string) => void
  onNewSeed: () => void
  onSubmitResponse: (response: Record<string, unknown>, grade: number, hintsUsed: number) => void
  onOpenProfilePopover: () => void
  onReturnToAtlas: () => void
}

function normalizeMcqOption(raw: string | McqOption, idx: number): McqOption {
  if (typeof raw === 'string') {
    return {
      id: `opt_${idx}`,
      label: String.fromCharCode(65 + idx),
      text: raw,
    }
  }
  return {
    id: raw.id ?? `opt_${idx}`,
    label: raw.label ?? String.fromCharCode(65 + idx),
    text: raw.text ?? '',
    code: raw.code,
  }
}

function formatModeLabel(mode: string): string {
  switch (mode) {
    case 'mcq':
      return 'Multiple Choice'
    case 'bug_hunt':
      return 'Bug Hunt'
    case 'cpp_code':
      return 'C++20 Sandbox'
    case 'memory_trace':
      return 'Memory Trace'
    default:
      return mode.replace(/_/g, ' ')
  }
}

function formatScheduledDays(days: number): string {
  if (!Number.isFinite(days) || days <= 0) {
    return 'Due soon'
  }
  if (days < 1) {
    const hours = Math.max(1, Math.round(days * 24))
    return `${hours}h`
  }
  return `${days.toFixed(1)}d`
}

export function ExerciseWidget({
  exercise,
  nodeTier,
  templateIds,
  activeTemplateId,
  loading,
  submitting,
  submitResult,
  submitError,
  sandboxFallbackNotice,
  runtimeMode,
  cppSandboxAvailable,
  syncedCppLine,
  codeFontSize,
  activeProfileSlug,
  primerBanner,
  onSelectTemplate,
  onNewSeed,
  onSubmitResponse,
  onOpenProfilePopover,
  onReturnToAtlas,
}: ExerciseWidgetProps) {
  const [selectedLine, setSelectedLine] = useState<number | null>(null)
  const [selectedMcqIndex, setSelectedMcqIndex] = useState<number | null>(null)
  const [revealedHints, setRevealedHints] = useState<number>(0)
  const [selectedGrade, setSelectedGrade] = useState<number>(3)

  // Reset local interactive selection whenever exercise instance or seed changes
  useEffect(() => {
    setSelectedLine(null)
    setSelectedMcqIndex(null)
    setRevealedHints(0)
    setSelectedGrade(3)
  }, [exercise?.template_id, exercise?.seed])

  if (loading) {
    return (
      <div className="exercise-layout">
        <div className="exercise-scroll-body">
          <p className="workstation-note">Preparing interactive exercise...</p>
        </div>
      </div>
    )
  }

  if (!exercise) {
    return (
      <div className="exercise-layout">
        <div className="exercise-scroll-body">
          <p className="workstation-note">No interactive exercise attached to this node yet.</p>
        </div>
      </div>
    )
  }

  const bugPayload =
    exercise.mode === 'bug_hunt' ? (exercise.payload as unknown as BugHuntPayload) : null
  const mcqPayload =
    exercise.mode === 'mcq' ? (exercise.payload as unknown as McqPayload) : null
  const showDesktopSandboxFallback =
    sandboxFallbackNotice !== null ||
    (exercise.mode === 'cpp_code' && (runtimeMode === 'wasm' || !cppSandboxAvailable))

  const hasSelection =
    exercise.mode === 'bug_hunt'
      ? selectedLine !== null
      : exercise.mode === 'mcq'
        ? selectedMcqIndex !== null
        : false

  const expectedLines: number[] =
    submitResult && Array.isArray(submitResult.details.expected_line_indices)
      ? (submitResult.details.expected_line_indices as number[])
      : []

  const expectedMcqIndex: number | null =
    submitResult && typeof submitResult.details.correct_index === 'number'
      ? submitResult.details.correct_index
      : null

  const handleSubmit = () => {
    if (!hasSelection || !activeProfileSlug || submitting) {
      return
    }
    if (exercise.mode === 'bug_hunt' && selectedLine !== null) {
      onSubmitResponse({ selected_line_index: selectedLine }, selectedGrade, revealedHints)
    } else if (exercise.mode === 'mcq' && selectedMcqIndex !== null) {
      onSubmitResponse({ selected_index: selectedMcqIndex }, selectedGrade, revealedHints)
    }
  }

  return (
    <div className="exercise-layout">
      {/* Scrollable Center Exercise Body */}
      <div className="exercise-scroll-body">
        {primerBanner}

        {/* Clean Top Exercise Strip (No raw SEED #... dev clutter) */}
        <div className="exercise-meta-bar">
          <div className="exercise-meta-left">
            <span className="exercise-mode-badge">{formatModeLabel(exercise.mode)}</span>
            {templateIds.length > 1 && (
              <div className="template-switcher" role="group" aria-label="Node Problem Templates">
                {templateIds.map((tid, idx) => (
                  <button
                    key={tid}
                    type="button"
                    className={`sm-btn sm-btn--subtle${activeTemplateId === tid ? ' sm-btn--active' : ''}`}
                    onClick={() => {
                      soundEngine.play('step_tick')
                      onSelectTemplate(tid)
                    }}
                  >
                    Drill {idx + 1}
                  </button>
                ))}
              </div>
            )}
          </div>

          <div className="exercise-meta-right">
            <button
              type="button"
              className="sm-btn sm-btn--subtle"
              onClick={onNewSeed}
              disabled={submitting}
              title={`Generate a new variation (current seed #${exercise.seed} · ~${exercise.estimated_seconds}s)`}
            >
              ↻ New Variation
            </button>
          </div>
        </div>

        {/* Large, Confident KaTeX Problem Prompt */}
        <div className="exercise-prompt-box">
          <MathMarkdown text={exercise.prompt_markdown} />
        </div>

        {/* Mode 1: Bug Hunt — Tactile Clickable C++20 Lines synced to Systems Lens */}
        {exercise.mode === 'bug_hunt' && bugPayload && Array.isArray(bugPayload.cpp_lines) && (
          <div className="bughunt-editor">
            <div className="bughunt-header">
              <span className="bughunt-filename">exercise.cpp</span>
              <span className="pane-meta">C++20 · x86-64 · Click the faulty line</span>
            </div>
            <div
              className="bughunt-lines"
              role="radiogroup"
              aria-label="Clickable C++20 source lines"
              style={{ fontSize: `${codeFontSize}px` }}
            >
              {bugPayload.cpp_lines.map((lineText, idx) => {
                const isSelected = selectedLine === idx
                const isSynced = syncedCppLine === idx
                const isExpected = submitResult !== null && expectedLines.includes(idx)
                const isWrongChoice =
                  submitResult !== null && !submitResult.correct && isSelected && !isExpected

                const lineClass = [
                  'bughunt-line',
                  isSelected ? 'bughunt-line--selected' : '',
                  isSynced ? 'bughunt-line--synced' : '',
                  isExpected ? 'bughunt-line--correct' : '',
                  isWrongChoice ? 'bughunt-line--wrong' : '',
                ]
                  .filter(Boolean)
                  .join(' ')

                return (
                  <button
                    key={idx}
                    type="button"
                    role="radio"
                    aria-checked={isSelected}
                    disabled={submitResult !== null}
                    className={lineClass}
                    onMouseEnter={() => {
                      if (submitResult === null) {
                        soundEngine.playHoverChime(nodeTier, `line-${idx}`)
                      }
                    }}
                    onClick={() => {
                      soundEngine.playNodeClick(nodeTier, false)
                      setSelectedLine(idx)
                    }}
                  >
                    <span className="bughunt-gutter-marker" aria-hidden="true">
                      {isSynced ? '▶' : isSelected ? '●' : ''}
                    </span>
                    <span className="bughunt-lineno">{idx + 1}</span>
                    <code className="bughunt-code">{lineText}</code>
                    {isExpected && <span className="bughunt-tag bughunt-tag--fault">ROOT FAULT</span>}
                  </button>
                )
              })}
            </div>
          </div>
        )}

        {/* Mode 2: Multiple Choice — Chunky Tactile Keycap Answer Cards */}
        {exercise.mode === 'mcq' && mcqPayload && Array.isArray(mcqPayload.options) && (
          <div className="mcq-list" role="radiogroup" aria-label="Answer options">
            {mcqPayload.options.map((rawOpt, idx) => {
              const opt = normalizeMcqOption(rawOpt, idx)
              const isSelected = selectedMcqIndex === idx
              const isExpected = submitResult !== null && expectedMcqIndex === idx
              const isWrongChoice =
                submitResult !== null && !submitResult.correct && isSelected && !isExpected

              const optClass = [
                'mcq-option',
                isSelected ? 'mcq-option--selected' : '',
                isExpected ? 'mcq-option--correct' : '',
                isWrongChoice ? 'mcq-option--wrong' : '',
              ]
                .filter(Boolean)
                .join(' ')

              return (
                <button
                  key={opt.id ?? idx}
                  type="button"
                  role="radio"
                  aria-checked={isSelected}
                  disabled={submitResult !== null}
                  className={optClass}
                  onMouseEnter={() => {
                    if (submitResult === null) {
                      soundEngine.playHoverChime(nodeTier, `mcq-${idx}`)
                    }
                  }}
                  onClick={() => {
                    soundEngine.playNodeClick(nodeTier, false)
                    setSelectedMcqIndex(idx)
                  }}
                >
                  <span className="mcq-label">{opt.label}</span>
                  <div className="mcq-content">
                    {opt.text && <MathMarkdown text={opt.text} inline />}
                    {opt.code && <code className="mcq-code">{opt.code}</code>}
                  </div>
                </button>
              )
            })}
          </div>
        )}

        {/* Graceful Web Fallback for Desktop-Only Live C++20 Sandbox Exercises */}
        {showDesktopSandboxFallback && (
          <div className="desktop-required-notice" role="status">
            <div className="desktop-required-head">
              <span className="desktop-required-badge">Native Desktop Build Required</span>
              <span className="desktop-required-meta">
                {runtimeMode === 'wasm' ? 'Trace Playback Mode' : 'Sandbox Offline'}
              </span>
            </div>
            <p className="workstation-note">
              {sandboxFallbackNotice ??
                'Live C++20 compilation and isolated OS process tracing require the native desktop build. Use the Systems Lens panel on the right to scrub deterministic hardware traces.'}
            </p>
          </div>
        )}

        {/* Progressive Hint Ladder */}
        {exercise.hint_ladder.length > 0 && (
          <div className="hint-section">
            {revealedHints > 0 && (
              <div className="hint-list">
                {exercise.hint_ladder.slice(0, revealedHints).map((hint, idx) => (
                  <div key={idx} className="hint-item">
                    <span className="hint-idx">Hint {idx + 1}</span>
                    <MathMarkdown text={hint} inline />
                  </div>
                ))}
              </div>
            )}

            {submitResult === null && revealedHints < exercise.hint_ladder.length && (
              <button
                type="button"
                className="sm-btn sm-btn--subtle"
                onClick={() => {
                  soundEngine.play('step_tick')
                  setRevealedHints((h) => Math.min(exercise.hint_ladder.length, h + 1))
                }}
              >
                ? Reveal Hint ({revealedHints}/{exercise.hint_ladder.length})
              </button>
            )}
          </div>
        )}

        {submitError && (
          <div className="fault-banner" role="alert">
            {submitError}
          </div>
        )}

        {/* Post-Submission Result, FSRS-6 Telemetry & Solution Explanation */}
        {submitResult !== null && (
          <div
            className={`result-panel${submitResult.correct ? ' result-panel--correct' : ' result-panel--wrong'}`}
            role="status"
          >
            <div className="result-panel-head">
              <span className="result-verdict">
                {submitResult.correct ? '✓ Verified Correct' : '✕ Fault Detected'}
              </span>
              <span className="result-mastery-delta">
                Node Mastery: <strong>{Math.round(submitResult.node_progress.mastery * 100)}%</strong>
              </span>
            </div>

            <p className="result-feedback">{submitResult.feedback}</p>

            <div className="result-explanation">
              <MathMarkdown text={submitResult.solution_explanation_md} />
            </div>

            <div className="fsrs-telemetry-strip">
              <span>
                Stability: <code>{submitResult.fsrs_card.stability.toFixed(2)}d</code>
              </span>
              <span>
                Difficulty: <code>{submitResult.fsrs_card.difficulty.toFixed(2)}/10</code>
              </span>
              <span>
                Next Review:{' '}
                <code>{formatScheduledDays(submitResult.review_log.scheduled_days)}</code>
              </span>
              <span>
                Reps: <code>{submitResult.fsrs_card.reps}</code>
              </span>
            </div>
          </div>
        )}
      </div>

      {/* Docked Bottom Action Bar (Eliminates bottom dead space cleanly) */}
      <footer className="exercise-footer-dock">
        {submitResult === null ? (
          !activeProfileSlug ? (
            <button
              type="button"
              className="sm-btn sm-btn--exec sm-btn--wide"
              onClick={onOpenProfilePopover}
            >
              Choose or Create Profile to Save Progress
            </button>
          ) : !showDesktopSandboxFallback ? (
            <div className="exercise-action-bar">
              <div className="fsrs-grade-picker" role="group" aria-label="Recall Confidence">
                <span className="fsrs-grade-label">Recall Confidence:</span>
                {[
                  { g: 2, label: 'Hard' },
                  { g: 3, label: 'Good' },
                  { g: 4, label: 'Easy' },
                ].map((item) => (
                  <button
                    key={item.g}
                    type="button"
                    className={`sm-btn sm-btn--grade${selectedGrade === item.g ? ' sm-btn--active' : ''}`}
                    onClick={() => {
                      soundEngine.play('step_tick')
                      setSelectedGrade(item.g)
                    }}
                  >
                    {item.label}
                  </button>
                ))}
              </div>

              <button
                type="button"
                className="sm-btn sm-btn--exec sm-btn--submit"
                disabled={!hasSelection || submitting}
                onClick={handleSubmit}
              >
                {submitting ? 'Grading...' : 'Submit Answer'}
              </button>
            </div>
          ) : (
            <div className="exercise-action-bar">
              <span className="fsrs-grade-label">
                Inspect hardware execution steps in the Systems Lens →
              </span>
              <button type="button" className="sm-btn" onClick={onReturnToAtlas}>
                ◀ Return to Atlas
              </button>
            </div>
          )
        ) : (
          <div className="exercise-action-bar">
            <button type="button" className="sm-btn sm-btn--grade" onClick={onNewSeed}>
              ↻ Practice New Variation
            </button>
            <button
              type="button"
              className="sm-btn sm-btn--exec sm-btn--submit"
              onClick={onReturnToAtlas}
            >
              ◀ Return to Atlas
            </button>
          </div>
        )}
      </footer>
    </div>
  )
}
