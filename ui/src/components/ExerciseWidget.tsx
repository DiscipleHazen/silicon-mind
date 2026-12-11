import { useEffect, useState } from 'react'
import type {
  BugHuntPayload,
  ExerciseSubmitResult,
  InstantiatedExercise,
  McqOption,
  McqPayload,
  ProfileSummary,
  RuntimeMode,
} from '../ipc/types'
import { MathMarkdown } from './MathMarkdown'
import { ProfileBar } from './ProfileBar'

export interface ExerciseWidgetProps {
  exercise: InstantiatedExercise | null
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
  profiles: ProfileSummary[]
  profileBusy: boolean
  profileError: string | null
  onSelectTemplate: (templateId: string) => void
  onNewSeed: () => void
  onSubmitResponse: (response: Record<string, unknown>, grade: number, hintsUsed: number) => void
  onSelectProfile: (slug: string) => Promise<void>
  onCreateProfile: (displayName: string) => Promise<void>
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
  profiles,
  profileBusy,
  profileError,
  onSelectTemplate,
  onNewSeed,
  onSubmitResponse,
  onSelectProfile,
  onCreateProfile,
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
      <div className="exercise-stage-card">
        <p className="workstation-note">Instantiating deterministic exercise from C++20 Core...</p>
      </div>
    )
  }

  if (!exercise) {
    return (
      <div className="exercise-stage-card">
        <p className="workstation-note">No parameterized exercise template attached to this node yet.</p>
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
    <div className="exercise-stage">
      {/* Exercise Meta Strip + Template Selector + Deterministic Seed */}
      <div className="exercise-meta-bar">
        <div className="exercise-meta-left">
          <span className="exercise-mode-badge">{exercise.mode.replace(/_/g, ' ').toUpperCase()}</span>
          <span className="exercise-seed-tag">SEED #{exercise.seed}</span>
          <span className="exercise-time-tag">~{exercise.estimated_seconds}s</span>
        </div>

        <div className="exercise-meta-right">
          {templateIds.length > 1 && (
            <div className="template-switcher" role="group" aria-label="Node Problem Templates">
              {templateIds.map((tid, idx) => (
                <button
                  key={tid}
                  type="button"
                  className={`sm-btn${activeTemplateId === tid ? ' sm-btn--active' : ''}`}
                  onClick={() => onSelectTemplate(tid)}
                >
                  Drill {idx + 1}
                </button>
              ))}
            </div>
          )}

          <button type="button" className="sm-btn" onClick={onNewSeed} disabled={submitting}>
            ↺ New Seed
          </button>
        </div>
      </div>

      {/* KaTeX Rendered Problem Prompt */}
      <div className="exercise-prompt-box">
        <MathMarkdown text={exercise.prompt_markdown} />
      </div>

      {/* Mode 1: Bug Hunt — Clickable C++20 Lines synced to Systems Lens */}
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
                  onClick={() => setSelectedLine(idx)}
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

      {/* Mode 2: Multiple Choice Question */}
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
                onClick={() => setSelectedMcqIndex(idx)}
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
              {runtimeMode === 'wasm' ? 'WASM SHOWCASE // TRACE PLAYBACK MODE' : 'SANDBOX OFFLINE'}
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
                  <span className="hint-idx">HINT {idx + 1}</span>
                  <MathMarkdown text={hint} inline />
                </div>
              ))}
            </div>
          )}

          {submitResult === null && revealedHints < exercise.hint_ladder.length && (
            <button
              type="button"
              className="sm-btn"
              onClick={() => setRevealedHints((h) => Math.min(exercise.hint_ladder.length, h + 1))}
            >
              ? Reveal Hint ({revealedHints}/{exercise.hint_ladder.length})
            </button>
          )}
        </div>
      )}

      {/* Guardrail #4: If no local profile exists yet, prompt cleanly inline before exercise.submit */}
      {!activeProfileSlug && submitResult === null && (
        <div className="no-profile-guard">
          <p className="no-profile-guard-msg">
            Create or select a local SQLite profile below before submitting so FSRS-6 can persist
            your mastery and illuminate the Complexity Map.
          </p>
          <ProfileBar
            profiles={profiles}
            activeSlug={activeProfileSlug}
            busy={profileBusy}
            compact
            errorMessage={profileError}
            onSelectProfile={onSelectProfile}
            onCreateProfile={onCreateProfile}
          />
        </div>
      )}

      {submitError && (
        <div className="fault-banner" role="alert">
          {submitError}
        </div>
      )}

      {/* Pre-Submission Action Row */}
      {submitResult === null && !showDesktopSandboxFallback && (
        <div className="exercise-action-bar">
          <div className="fsrs-grade-picker" role="group" aria-label="FSRS-6 Confidence Grade">
            <span className="fsrs-grade-label">Recall Confidence:</span>
            {[
              { g: 2, label: 'Hard' },
              { g: 3, label: 'Good' },
              { g: 4, label: 'Easy' },
            ].map((item) => (
              <button
                key={item.g}
                type="button"
                className={`sm-btn${selectedGrade === item.g ? ' sm-btn--active' : ''}`}
                onClick={() => setSelectedGrade(item.g)}
              >
                {item.label}
              </button>
            ))}
          </div>

          <button
            type="button"
            className="sm-btn sm-btn--exec"
            disabled={!hasSelection || !activeProfileSlug || submitting}
            onClick={handleSubmit}
          >
            {submitting ? 'Grading in C++20 Core...' : 'Submit Answer'}
          </button>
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
              {submitResult.correct ? '✓ VERIFIED CORRECT' : '✕ FAULT DETECTED'}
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
              FSRS-6 Stability: <code>{submitResult.fsrs_card.stability.toFixed(2)}d</code>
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

          <div className="result-actions">
            <button type="button" className="sm-btn" onClick={onNewSeed}>
              Practice New Seed ↺
            </button>
            <button type="button" className="sm-btn sm-btn--exec" onClick={onReturnToAtlas}>
              ◀ Return to Complexity Map
            </button>
          </div>
        </div>
      )}
    </div>
  )
}
