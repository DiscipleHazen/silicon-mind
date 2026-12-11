import { useState, type FormEvent } from 'react'
import type { ProfileSummary } from '../ipc/types'

export interface ProfileBarProps {
  profiles: ProfileSummary[]
  activeSlug: string | null
  busy: boolean
  compact?: boolean
  errorMessage?: string | null
  onSelectProfile: (slug: string) => Promise<void>
  onCreateProfile: (displayName: string) => Promise<void>
}

export function ProfileBar({
  profiles,
  activeSlug,
  busy,
  compact = false,
  errorMessage,
  onSelectProfile,
  onCreateProfile,
}: ProfileBarProps) {
  const [creating, setCreating] = useState<boolean>(false)
  const [nameInput, setNameInput] = useState<string>('')
  const [localError, setLocalError] = useState<string | null>(null)

  const showCreateForm = creating || profiles.length === 0
  const activeProfile = profiles.find((p) => p.profile_slug === activeSlug) ?? null

  const handleSubmit = async (event: FormEvent) => {
    event.preventDefault()
    const trimmed = nameInput.trim()
    if (trimmed.length < 2) {
      setLocalError('Enter at least 2 characters for your local profile name.')
      return
    }
    setLocalError(null)
    try {
      await onCreateProfile(trimmed)
      setNameInput('')
      setCreating(false)
    } catch (err) {
      setLocalError(err instanceof Error ? err.message : String(err))
    }
  }

  return (
    <div className={compact ? 'profile-bar profile-bar--compact' : 'profile-bar'}>
      <div className="profile-bar-main">
        <span className="profile-bar-kicker">LOCAL SQLITE PROFILE</span>

        {profiles.length > 0 && (
          <div className="profile-select-wrap">
            <select
              className="sm-select"
              aria-label="Select local SQLite profile"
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

            {activeProfile && !compact && (
              <span className="profile-meta-pill">
                {activeProfile.node_count} nodes · {activeProfile.card_count} cards
              </span>
            )}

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
        )}
      </div>

      {showCreateForm && (
        <form className="profile-create-form" onSubmit={(e) => void handleSubmit(e)}>
          <input
            type="text"
            className="sm-input"
            placeholder="Local profile name (e.g., Ada, Lab Bench)"
            value={nameInput}
            disabled={busy}
            maxLength={48}
            onChange={(e) => setNameInput(e.target.value)}
            aria-label="New local profile display name"
          />
          <button
            type="submit"
            className="sm-btn sm-btn--exec"
            disabled={busy || nameInput.trim().length < 2}
          >
            {busy ? 'Creating...' : 'Create Local Profile'}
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
