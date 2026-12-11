import { useEffect, useRef, useState, type FormEvent } from 'react'
import type { ProfileSummary } from '../ipc/types'

export interface ProfileBarProps {
  profiles: ProfileSummary[]
  activeSlug: string | null
  busy: boolean
  compact?: boolean
  variant?: 'popover' | 'inline'
  open?: boolean
  onOpenChange?: (open: boolean) => void
  errorMessage?: string | null
  onSelectProfile: (slug: string) => Promise<void>
  onCreateProfile: (displayName: string) => Promise<void>
}

export function ProfileBar({
  profiles,
  activeSlug,
  busy,
  compact = false,
  variant = 'inline',
  open,
  onOpenChange,
  errorMessage,
  onSelectProfile,
  onCreateProfile,
}: ProfileBarProps) {
  const [internalOpen, setInternalOpen] = useState<boolean>(false)
  const [creating, setCreating] = useState<boolean>(false)
  const [nameInput, setNameInput] = useState<string>('')
  const [localError, setLocalError] = useState<string | null>(null)
  const popoverRootRef = useRef<HTMLDivElement | null>(null)

  const popoverOpen = open ?? internalOpen
  const setPopoverOpen = (next: boolean | ((prev: boolean) => boolean)) => {
    const resolved = typeof next === 'function' ? next(popoverOpen) : next
    if (open === undefined) {
      setInternalOpen(resolved)
    }
    onOpenChange?.(resolved)
  }

  const activeProfile = profiles.find((p) => p.profile_slug === activeSlug) ?? null

  // Close popover cleanly on outside click or Escape
  useEffect(() => {
    if (variant !== 'popover' || !popoverOpen) {
      return
    }
    const handlePointerDown = (event: PointerEvent) => {
      if (popoverRootRef.current && !popoverRootRef.current.contains(event.target as Node)) {
        if (open === undefined) {
          setInternalOpen(false)
        }
        onOpenChange?.(false)
      }
    }
    const handleKeyDown = (event: KeyboardEvent) => {
      if (event.key === 'Escape') {
        if (open === undefined) {
          setInternalOpen(false)
        }
        onOpenChange?.(false)
      }
    }
    window.addEventListener('pointerdown', handlePointerDown)
    window.addEventListener('keydown', handleKeyDown)
    return () => {
      window.removeEventListener('pointerdown', handlePointerDown)
      window.removeEventListener('keydown', handleKeyDown)
    }
  }, [variant, popoverOpen, open, onOpenChange])

  const handleSubmit = async (event: FormEvent) => {
    event.preventDefault()
    const trimmed = nameInput.trim()
    if (trimmed.length < 2) {
      setLocalError('Enter at least 2 characters for your profile name.')
      return
    }
    setLocalError(null)
    try {
      await onCreateProfile(trimmed)
      setNameInput('')
      setCreating(false)
      setPopoverOpen(false)
    } catch (err) {
      setLocalError(err instanceof Error ? err.message : String(err))
    }
  }

  // Top-Bar Popover Variant
  if (variant === 'popover') {
    const buttonLabel = activeProfile ? activeProfile.display_name : 'Profile'

    return (
      <div ref={popoverRootRef} className="profile-popover-root">
        <button
          type="button"
          className={`sm-btn profile-trigger-btn${popoverOpen ? ' sm-btn--active' : ''}`}
          aria-haspopup="dialog"
          aria-expanded={popoverOpen}
          disabled={busy}
          onClick={() => {
            setLocalError(null)
            setPopoverOpen((v) => !v)
          }}
        >
          <span className="profile-trigger-kicker">Profile</span>
          {activeProfile && <span className="profile-trigger-name">{buttonLabel}</span>}
          <span className="profile-trigger-caret" aria-hidden="true">
            {popoverOpen ? '▴' : '▾'}
          </span>
        </button>

        {popoverOpen && (
          <div className="profile-popover-panel" role="dialog" aria-label="Switch or Create Profile">
            <div className="profile-popover-head">
              <span className="profile-popover-title">Profiles</span>
              {profiles.length > 0 && (
                <button
                  type="button"
                  className="sm-btn sm-btn--subtle"
                  disabled={busy}
                  onClick={() => {
                    setLocalError(null)
                    setCreating((v) => !v)
                  }}
                >
                  {creating ? 'Cancel' : '+ New'}
                </button>
              )}
            </div>

            {profiles.length > 0 && (
              <div className="profile-popover-list" role="listbox" aria-label="Available profiles">
                {profiles.map((p) => {
                  const isActive = p.profile_slug === activeSlug
                  return (
                    <button
                      key={p.profile_slug}
                      type="button"
                      role="option"
                      aria-selected={isActive}
                      disabled={busy}
                      className={`profile-popover-item${isActive ? ' profile-popover-item--active' : ''}`}
                      onClick={() => {
                        void onSelectProfile(p.profile_slug).then(() => setPopoverOpen(false))
                      }}
                    >
                      <span className="profile-popover-item-name">{p.display_name}</span>
                      <span className="profile-popover-item-meta">
                        {p.review_count} {p.review_count === 1 ? 'review' : 'reviews'}
                      </span>
                    </button>
                  )
                })}
              </div>
            )}

            {(creating || profiles.length === 0) && (
              <form className="profile-popover-form" onSubmit={(e) => void handleSubmit(e)}>
                <input
                  type="text"
                  className="sm-input"
                  placeholder="Profile name (e.g., Ada)"
                  value={nameInput}
                  disabled={busy}
                  maxLength={48}
                  autoFocus
                  onChange={(e) => setNameInput(e.target.value)}
                  aria-label="New profile name"
                />
                <button
                  type="submit"
                  className="sm-btn sm-btn--exec sm-btn--wide"
                  disabled={busy || nameInput.trim().length < 2}
                >
                  {busy ? 'Creating...' : 'Create Profile'}
                </button>
              </form>
            )}

            {(localError || errorMessage) && (
              <div className="fault-banner" role="alert">
                {localError ?? errorMessage}
              </div>
            )}
          </div>
        )}
      </div>
    )
  }

  // Inline Variant (used inside ExerciseWidget no-profile guard)
  const showCreateForm = creating || profiles.length === 0

  return (
    <div className={compact ? 'profile-bar profile-bar--compact' : 'profile-bar'}>
      {profiles.length > 0 && (
        <div className="profile-bar-main">
          <div className="profile-select-wrap">
            <select
              className="sm-select"
              aria-label="Select profile"
              value={activeSlug ?? ''}
              disabled={busy}
              onChange={(e) => {
                if (e.target.value) {
                  void onSelectProfile(e.target.value)
                }
              }}
            >
              {!activeSlug && <option value="">Select profile...</option>}
              {profiles.map((p) => (
                <option key={p.profile_slug} value={p.profile_slug}>
                  {p.display_name} ({p.review_count} reviews)
                </option>
              ))}
            </select>

            <button
              type="button"
              className="sm-btn"
              disabled={busy}
              onClick={() => {
                setLocalError(null)
                setCreating((v) => !v)
              }}
            >
              {creating ? 'Cancel' : '+ New Profile'}
            </button>
          </div>
        </div>
      )}

      {showCreateForm && (
        <form className="profile-create-form" onSubmit={(e) => void handleSubmit(e)}>
          <input
            type="text"
            className="sm-input"
            placeholder="Profile name (e.g., Ada, Lab Bench)"
            value={nameInput}
            disabled={busy}
            maxLength={48}
            onChange={(e) => setNameInput(e.target.value)}
            aria-label="New profile display name"
          />
          <button
            type="submit"
            className="sm-btn sm-btn--exec"
            disabled={busy || nameInput.trim().length < 2}
          >
            {busy ? 'Creating...' : 'Create Profile'}
          </button>
        </form>
      )}

      {(localError || errorMessage) && (
        <div className="fault-banner" role="alert">
          {localError ?? errorMessage}
        </div>
      )}
    </div>
  )
}
