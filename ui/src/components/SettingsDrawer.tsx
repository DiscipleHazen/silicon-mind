import { useEffect, useState } from 'react'
import type { AbiConvention } from '../ipc/types'

export type ThemePresetId =
  | 'silicon-studio'
  | 'oscilloscope-amber'
  | 'monochrome-lab'
  | 'high-contrast'

export type TextureMode = 'on' | 'off'

interface ThemePresetOption {
  id: ThemePresetId
  name: string
  detail: string
  badge?: string
}

const THEME_PRESETS: readonly ThemePresetOption[] = [
  {
    id: 'silicon-studio',
    name: 'Silicon Studio',
    detail: 'Matte graphite · Phosphor Teal & Ice Blue',
    badge: 'DEFAULT',
  },
  {
    id: 'oscilloscope-amber',
    name: 'Oscilloscope Amber',
    detail: 'Charcoal · Warm Phosphor Amber & Steel Cyan',
  },
  {
    id: 'monochrome-lab',
    name: 'Monochrome Lab',
    detail: 'Neutral obsidian · Chalk White & Muted Silver',
  },
  {
    id: 'high-contrast',
    name: 'High-Contrast Lab',
    detail: 'Jet black · High-visibility Emerald & Sky',
  },
]

export interface SettingsDrawerProps {
  isOpen: boolean
  theme: ThemePresetId
  textures: TextureMode
  abi: AbiConvention
  sfxEnabled: boolean
  sfxVolume: number
  codeFontSize: number
  activeProfileSlug: string | null
  onThemeChange: (theme: ThemePresetId) => void
  onTexturesChange: (textures: TextureMode) => void
  onAbiChange: (abi: AbiConvention) => void
  onSfxEnabledChange: (enabled: boolean) => void
  onSfxVolumeChange: (volume: number) => void
  onCodeFontSizeChange: (size: number) => void
  onExportProfile: () => Promise<string>
  onResetProfile: (confirmToken: string) => Promise<void>
  onClose: () => void
}

export function SettingsDrawer({
  isOpen,
  theme,
  textures,
  abi,
  sfxEnabled,
  sfxVolume,
  codeFontSize,
  activeProfileSlug,
  onThemeChange,
  onTexturesChange,
  onAbiChange,
  onSfxEnabledChange,
  onSfxVolumeChange,
  onCodeFontSizeChange,
  onExportProfile,
  onResetProfile,
  onClose,
}: SettingsDrawerProps) {
  const [resetOpen, setResetOpen] = useState<boolean>(false)
  const [resetInput, setResetInput] = useState<string>('')
  const [dataStatus, setDataStatus] = useState<string | null>(null)
  const [dataError, setDataError] = useState<string | null>(null)
  const [dataBusy, setDataBusy] = useState<boolean>(false)

  useEffect(() => {
    if (!isOpen) {
      setResetOpen(false)
      setResetInput('')
      setDataStatus(null)
      setDataError(null)
      return
    }

    const handleKeyDown = (event: KeyboardEvent) => {
      if (event.key === 'Escape') {
        onClose()
      }
    }

    window.addEventListener('keydown', handleKeyDown)
    return () => window.removeEventListener('keydown', handleKeyDown)
  }, [isOpen, onClose])

  if (!isOpen) {
    return null
  }

  const handleExport = async () => {
    setDataBusy(true)
    setDataError(null)
    setDataStatus(null)
    try {
      const msg = await onExportProfile()
      setDataStatus(msg)
    } catch (err) {
      setDataError(err instanceof Error ? err.message : String(err))
    } finally {
      setDataBusy(false)
    }
  }

  const handleConfirmReset = async () => {
    setDataBusy(true)
    setDataError(null)
    setDataStatus(null)
    try {
      await onResetProfile(resetInput.trim())
      setResetInput('')
      setResetOpen(false)
      setDataStatus('Profile mastery, FSRS-6 cards, and review logs cleared.')
    } catch (err) {
      setDataError(err instanceof Error ? err.message : String(err))
    } finally {
      setDataBusy(false)
    }
  }

  return (
    <div className="drawer-layer" role="presentation">
      <div className="drawer-scrim" aria-hidden="true" onClick={onClose} />

      <aside
        id="settings-drawer"
        className="settings-drawer"
        role="dialog"
        aria-modal="true"
        aria-label="Workstation Settings"
      >
        <div className="sm-pane-bar">
          <div className="pane-tab pane-tab--active">
            <span aria-hidden="true">⚙</span>
            <span>SETTINGS</span>
          </div>

          <button
            type="button"
            className="sm-btn sm-btn--icon"
            onClick={onClose}
            aria-label="Close Settings"
            title="Close (Esc)"
          >
            ✕
          </button>
        </div>

        <div className="drawer-body">
          {/* Audio & Feedback */}
          <section className="settings-section" aria-labelledby="settings-audio-heading">
            <div className="settings-section-head">
              <h2 id="settings-audio-heading" className="settings-heading">
                Audio &amp; Feedback
              </h2>
              <span className="settings-attr">Web Audio</span>
            </div>

            <div className="setting-row">
              <div className="setting-row-copy">
                <span className="setting-row-title">Master SFX</span>
                <span className="setting-row-detail">Chimes, mastery chords &amp; scrubber ticks</span>
              </div>
              <div className="segmented-control" role="group" aria-label="Master SFX">
                <button
                  type="button"
                  className={`segmented-btn${sfxEnabled ? ' segmented-btn--active' : ''}`}
                  aria-pressed={sfxEnabled}
                  onClick={() => onSfxEnabledChange(true)}
                >
                  ON
                </button>
                <button
                  type="button"
                  className={`segmented-btn${!sfxEnabled ? ' segmented-btn--active' : ''}`}
                  aria-pressed={!sfxEnabled}
                  onClick={() => onSfxEnabledChange(false)}
                >
                  OFF
                </button>
              </div>
            </div>

            <div className="setting-row">
              <div className="setting-row-copy">
                <span className="setting-row-title">SFX Volume</span>
                <span className="setting-row-detail">{Math.round(sfxVolume * 100)}%</span>
              </div>
              <input
                type="range"
                className="sm-range sm-range--compact"
                min={0}
                max={1}
                step={0.05}
                value={sfxVolume}
                disabled={!sfxEnabled}
                aria-label="SFX Volume"
                onChange={(e) => onSfxVolumeChange(Number(e.target.value))}
              />
            </div>
          </section>

          {/* Color Scheme */}
          <section className="settings-section" aria-labelledby="settings-theme-heading">
            <div className="settings-section-head">
              <h2 id="settings-theme-heading" className="settings-heading">
                Color Scheme
              </h2>
              <code className="settings-attr">data-theme</code>
            </div>

            <div className="theme-list" role="radiogroup" aria-label="Color Scheme">
              {THEME_PRESETS.map((preset) => {
                const isSelected = theme === preset.id
                return (
                  <button
                    key={preset.id}
                    type="button"
                    role="radio"
                    aria-checked={isSelected}
                    className={`theme-option${isSelected ? ' theme-option--active' : ''}`}
                    onClick={() => onThemeChange(preset.id)}
                  >
                    <span className="theme-swatch" data-theme={preset.id} aria-hidden="true">
                      <span className="theme-swatch-chip theme-swatch-chip--exec" />
                      <span className="theme-swatch-chip theme-swatch-chip--inspect" />
                    </span>

                    <span className="theme-option-copy">
                      <span className="theme-option-row">
                        <span className="theme-option-name">{preset.name}</span>
                        {preset.badge && <span className="theme-option-badge">{preset.badge}</span>}
                      </span>
                      <span className="theme-option-detail">{preset.detail}</span>
                    </span>
                  </button>
                )
              })}
            </div>
          </section>

          {/* Calling Convention / ABI */}
          <section className="settings-section" aria-labelledby="settings-abi-heading">
            <div className="settings-section-head">
              <h2 id="settings-abi-heading" className="settings-heading">
                Hardware ABI
              </h2>
              <span className="settings-attr">Stack Frame</span>
            </div>

            <div className="setting-row">
              <div className="setting-row-copy">
                <span className="setting-row-title">Calling Convention</span>
                <span className="setting-row-detail">
                  Toggle 32-byte Win64 shadow space in 3D stack frames
                </span>
              </div>
              <div className="segmented-control" role="group" aria-label="Calling Convention">
                <button
                  type="button"
                  className={`segmented-btn${abi === 'sysv_amd64' ? ' segmented-btn--active' : ''}`}
                  aria-pressed={abi === 'sysv_amd64'}
                  onClick={() => onAbiChange('sysv_amd64')}
                >
                  SysV
                </button>
                <button
                  type="button"
                  className={`segmented-btn${abi === 'win64' ? ' segmented-btn--active' : ''}`}
                  aria-pressed={abi === 'win64'}
                  onClick={() => onAbiChange('win64')}
                >
                  Win64
                </button>
              </div>
            </div>
          </section>

          {/* Typography & Surface */}
          <section className="settings-section" aria-labelledby="settings-textures-heading">
            <div className="settings-section-head">
              <h2 id="settings-textures-heading" className="settings-heading">
                Surface &amp; Code Scale
              </h2>
              <code className="settings-attr">data-textures</code>
            </div>

            <div className="setting-row">
              <div className="setting-row-copy">
                <span className="setting-row-title">Machined Grid &amp; Grain</span>
                <span className="setting-row-detail">Micro-dot canvas and brushed toolbar</span>
              </div>

              <div className="segmented-control" role="group" aria-label="Surface Textures">
                <button
                  type="button"
                  className={`segmented-btn${textures === 'on' ? ' segmented-btn--active' : ''}`}
                  aria-pressed={textures === 'on'}
                  onClick={() => onTexturesChange('on')}
                >
                  ON
                </button>
                <button
                  type="button"
                  className={`segmented-btn${textures === 'off' ? ' segmented-btn--active' : ''}`}
                  aria-pressed={textures === 'off'}
                  onClick={() => onTexturesChange('off')}
                >
                  OFF
                </button>
              </div>
            </div>

            <div className="setting-row">
              <div className="setting-row-copy">
                <span className="setting-row-title">Code Font Size</span>
                <span className="setting-row-detail">{codeFontSize}px (12px–28px)</span>
              </div>
              <div className="segmented-control">
                <button
                  type="button"
                  className="segmented-btn"
                  onClick={() => onCodeFontSizeChange(Math.max(12, codeFontSize - 1))}
                >
                  A-
                </button>
                <button
                  type="button"
                  className="segmented-btn"
                  onClick={() => onCodeFontSizeChange(Math.min(28, codeFontSize + 1))}
                >
                  A+
                </button>
              </div>
            </div>
          </section>

          {/* Local SQLite Data & Safety */}
          <section className="settings-section" aria-labelledby="settings-data-heading">
            <div className="settings-section-head">
              <h2 id="settings-data-heading" className="settings-heading">
                Profile Data &amp; Safety
              </h2>
              <span className="settings-attr">{activeProfileSlug ?? 'No Profile'}</span>
            </div>

            <div className="settings-data-actions">
              <button
                type="button"
                className="sm-btn"
                disabled={!activeProfileSlug || dataBusy}
                onClick={() => void handleExport()}
              >
                Export Profile JSON
              </button>
              <button
                type="button"
                className="sm-btn sm-btn--fault"
                disabled={!activeProfileSlug || dataBusy}
                onClick={() => {
                  setResetOpen((v) => !v)
                  setResetInput('')
                  setDataError(null)
                }}
              >
                Reset Progress...
              </button>
            </div>

            {resetOpen && (
              <div className="reset-guard-box">
                <p className="reset-guard-copy">
                  Type <code>RESET</code> to clear mastery, FSRS-6 cards, and review logs for{' '}
                  <strong>{activeProfileSlug}</strong>.
                </p>
                <div className="reset-guard-row">
                  <input
                    type="text"
                    className="sm-input"
                    value={resetInput}
                    placeholder="Type RESET"
                    onChange={(e) => setResetInput(e.target.value)}
                    aria-label="Type RESET to confirm"
                  />
                  <button
                    type="button"
                    className="sm-btn sm-btn--fault"
                    disabled={resetInput.trim() !== 'RESET' || dataBusy}
                    onClick={() => void handleConfirmReset()}
                  >
                    Confirm Reset
                  </button>
                </div>
              </div>
            )}

            {dataStatus && <div className="settings-status-ok">{dataStatus}</div>}
            {dataError && (
              <div className="fault-banner" role="alert">
                {dataError}
              </div>
            )}
          </section>
        </div>

        <footer className="drawer-footer">
          Local SQLite profile engine active. Theme &amp; ABI propagate live to 3D hardware scenes.
        </footer>
      </aside>
    </div>
  )
}
