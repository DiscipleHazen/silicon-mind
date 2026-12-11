import { useCallback, useEffect, useState } from 'react'
import { soundEngine } from './audio/soundEngine'
import { ComplexityMap } from './components/ComplexityMap'
import { ProfileBar } from './components/ProfileBar'
import {
  SettingsDrawer,
  type TextureMode,
  type ThemePresetId,
} from './components/SettingsDrawer'
import { WorkspaceView } from './components/WorkspaceView'
import {
  createProfile,
  exportProfileJson,
  getMapState,
  getNodeDetail,
  getRuntimeMode,
  listProfiles,
  pingCore,
  resetProfile,
  selectProfile,
} from './ipc/bridge'
import type {
  AbiConvention,
  MapState,
  NodeDetail,
  ProfileSummary,
  RuntimeMode,
} from './ipc/types'

type ConnectionPhase = 'connecting' | 'connected' | 'error'
type ActiveScreen = 'atlas' | 'workspace'

function renderMasteryBlocks(mastery: number): string {
  const filled = Math.max(0, Math.min(5, Math.round(mastery * 5)))
  return '■'.repeat(filled) + '□'.repeat(5 - filled)
}

export default function App() {
  const [phase, setPhase] = useState<ConnectionPhase>('connecting')
  const [runtimeMode, setRuntimeMode] = useState<RuntimeMode>(() => getRuntimeMode())
  const [cppSandboxAvailable, setCppSandboxAvailable] = useState<boolean>(false)
  const [coreError, setCoreError] = useState<string | null>(null)

  const [screen, setScreen] = useState<ActiveScreen>('atlas')
  const [profiles, setProfiles] = useState<ProfileSummary[]>([])
  const [activeProfileSlug, setActiveProfileSlug] = useState<string | null>(null)
  const [profileBusy, setProfileBusy] = useState<boolean>(false)
  const [profileError, setProfileError] = useState<string | null>(null)
  const [profilePopoverOpen, setProfilePopoverOpen] = useState<boolean>(false)

  const [mapState, setMapState] = useState<MapState | null>(null)
  const [activeNodeId, setActiveNodeId] = useState<string | null>(null)
  const [nodeDetail, setNodeDetail] = useState<NodeDetail | null>(null)
  const [loadingNode, setLoadingNode] = useState<boolean>(false)
  const [nodeError, setNodeError] = useState<string | null>(null)

  const [theme, setTheme] = useState<ThemePresetId>('silicon-studio')
  const [textures, setTextures] = useState<TextureMode>('on')
  const [abi, setAbi] = useState<AbiConvention>('sysv_amd64')
  const [sfxEnabled, setSfxEnabled] = useState<boolean>(true)
  const [sfxVolume, setSfxVolume] = useState<number>(0.55)
  const [codeFontSize, setCodeFontSize] = useState<number>(15)
  const [settingsOpen, setSettingsOpen] = useState<boolean>(false)

  useEffect(() => {
    document.documentElement.setAttribute('data-theme', theme)
  }, [theme])

  useEffect(() => {
    document.documentElement.setAttribute('data-textures', textures)
  }, [textures])

  useEffect(() => {
    soundEngine.setEnabled(sfxEnabled)
    soundEngine.setVolume(sfxVolume)
  }, [sfxEnabled, sfxVolume])

  const refreshMapAndNode = useCallback(async (nodeIdToRefresh: string | null) => {
    const [nextMap, nextList] = await Promise.all([getMapState(), listProfiles()])
    setMapState(nextMap)
    setProfiles(nextList.profiles)
    setActiveProfileSlug(nextList.active_profile_slug)

    if (nodeIdToRefresh) {
      const detail = await getNodeDetail(nodeIdToRefresh)
      setNodeDetail(detail)
    }
  }, [])

  // Bootstrap C++20 Core handshake (Native WebView2 or Emscripten Wasm) + auto-restore profile
  const bootstrapCore = useCallback(async () => {
    setPhase('connecting')
    setCoreError(null)
    try {
      const { result } = await pingCore()
      if (result.status !== 'ok' || result.engine !== 'silicon-mind-core') {
        throw new Error(`Unexpected Core ping payload: ${JSON.stringify(result)}`)
      }

      setRuntimeMode(result.runtime ?? getRuntimeMode())
      setCppSandboxAvailable(Boolean(result.capabilities?.cpp_sandbox))

      const listed = await listProfiles()
      let chosenSlug = listed.active_profile_slug

      if (!chosenSlug && listed.profiles.length > 0) {
        const sorted = [...listed.profiles].sort(
          (a, b) => (b.last_opened_at_ms || 0) - (a.last_opened_at_ms || 0),
        )
        const selected = await selectProfile(sorted[0].profile_slug)
        chosenSlug = selected.active_profile_slug
      } else if (listed.profiles.length === 0) {
        // Auto-create & select a default zero-PII local Explorer profile on first UI launch
        const created = await createProfile({ display_name: 'Explorer', select: true })
        chosenSlug = created.profile.profile_slug
      }

      const [freshList, freshMap] = await Promise.all([listProfiles(), getMapState()])
      setProfiles(freshList.profiles)
      setActiveProfileSlug(freshList.active_profile_slug ?? chosenSlug)
      setMapState(freshMap)
      setPhase('connected')
    } catch (err) {
      setPhase('error')
      setCoreError(err instanceof Error ? err.message : String(err))
    }
  }, [])

  useEffect(() => {
    void bootstrapCore()
  }, [bootstrapCore])

  const handleSelectProfile = useCallback(
    async (slug: string) => {
      setProfileBusy(true)
      setProfileError(null)
      try {
        await selectProfile(slug)
        await refreshMapAndNode(screen === 'workspace' ? activeNodeId : null)
      } catch (err) {
        setProfileError(err instanceof Error ? err.message : String(err))
      } finally {
        setProfileBusy(false)
      }
    },
    [refreshMapAndNode, screen, activeNodeId],
  )

  const handleCreateProfile = useCallback(
    async (displayName: string) => {
      setProfileBusy(true)
      setProfileError(null)
      try {
        await createProfile({ display_name: displayName, select: true })
        await refreshMapAndNode(screen === 'workspace' ? activeNodeId : null)
      } catch (err) {
        const msg = err instanceof Error ? err.message : String(err)
        setProfileError(msg)
        throw err
      } finally {
        setProfileBusy(false)
      }
    },
    [refreshMapAndNode, screen, activeNodeId],
  )

  const handleOpenNode = useCallback(async (nodeId: string) => {
    setScreen('workspace')
    setActiveNodeId(nodeId)
    setLoadingNode(true)
    setNodeError(null)
    try {
      const detail = await getNodeDetail(nodeId)
      setNodeDetail(detail)
    } catch (err) {
      setNodeError(err instanceof Error ? err.message : String(err))
      setNodeDetail(null)
    } finally {
      setLoadingNode(false)
    }
  }, [])

  const handleReturnToAtlas = useCallback(() => {
    setScreen('atlas')
    void refreshMapAndNode(null)
  }, [refreshMapAndNode])

  const handleExportProfile = useCallback(async (): Promise<string> => {
    const exported = await exportProfileJson(activeProfileSlug ?? undefined)
    const jsonText = JSON.stringify(exported, null, 2)
    const blob = new Blob([jsonText], { type: 'application/json' })
    const url = URL.createObjectURL(blob)
    const anchor = document.createElement('a')
    anchor.href = url
    anchor.download = `silicon-mind-${activeProfileSlug ?? 'profile'}.json`
    document.body.appendChild(anchor)
    anchor.click()
    document.body.removeChild(anchor)
    URL.revokeObjectURL(url)
    return `Exported ${exported.review_logs.length} review log(s) and ${exported.node_progress.length} node(s).`
  }, [activeProfileSlug])

  const handleResetProfile = useCallback(
    async (confirmToken: string): Promise<void> => {
      await resetProfile(confirmToken, activeProfileSlug ?? undefined)
      await refreshMapAndNode(screen === 'workspace' ? activeNodeId : null)
    },
    [activeProfileSlug, refreshMapAndNode, screen, activeNodeId],
  )

  const statusDotClass =
    phase === 'connected'
      ? 'status-led status-led--connected'
      : phase === 'error'
        ? 'status-led status-led--error'
        : 'status-led status-led--connecting'

  const statusTooltip =
    phase === 'connected'
      ? runtimeMode === 'wasm'
        ? 'Connected to Silicon Mind C++20 Core (WebAssembly)'
        : 'Connected to Silicon Mind C++20 Core'
      : phase === 'error'
        ? `Core IPC Fault: ${coreError ?? 'Disconnected'}`
        : runtimeMode === 'wasm'
          ? 'Booting C++20 WebAssembly Core...'
          : 'Connecting to C++20 Core...'

  const overallPct = Math.round((mapState?.summary.overall_mastery ?? 0) * 100)
  const practicedNodes = mapState?.summary.practiced_nodes ?? 0
  const totalNodes = mapState?.summary.total_nodes ?? 5

  return (
    <div className="app-shell">
      <header className="hud-bar sm-toolbar">
        <div className="hud-left">
          {screen === 'workspace' ? (
            <>
              <button
                type="button"
                className="sm-btn sm-btn--nav"
                onClick={() => {
                  soundEngine.play('step_tick')
                  handleReturnToAtlas()
                }}
              >
                ◀ Atlas
              </button>
              {nodeDetail && (
                <div className="hud-node-crumb">
                  <span
                    className={`tier-swatch tier-swatch--${Math.max(0, Math.min(5, nodeDetail.tier))}`}
                    aria-hidden="true"
                  />
                  <span className="hud-node-title">
                    <span className="hud-node-tier">Tier {nodeDetail.tier}</span>
                    <span className="hud-node-sep" aria-hidden="true">
                      ·
                    </span>
                    <span className="hud-node-subject">{nodeDetail.subject_name}</span>
                    <span className="hud-node-sep" aria-hidden="true">
                      ·
                    </span>
                    <strong>{nodeDetail.title}</strong>
                  </span>
                </div>
              )}
            </>
          ) : (
            <div className="brand-cluster">
              <span
                className={statusDotClass}
                role="status"
                aria-label={statusTooltip}
                title={statusTooltip}
              />
              <h1 className="brand-title">SILICON MIND</h1>
            </div>
          )}
        </div>

        <div className="hud-right">
          <ProfileBar
            variant="popover"
            open={profilePopoverOpen}
            onOpenChange={setProfilePopoverOpen}
            profiles={profiles}
            activeSlug={activeProfileSlug}
            busy={profileBusy}
            errorMessage={profileError}
            onSelectProfile={handleSelectProfile}
            onCreateProfile={handleCreateProfile}
          />

          {screen === 'atlas' && (
            <div
              className="hud-mastery-pill"
              title={`Overall Mastery: ${overallPct}% (${practicedNodes} of ${totalNodes} nodes practiced)`}
            >
              <span className="hud-mastery-label">
                Mastery {overallPct}% · {practicedNodes}/{totalNodes}
              </span>
              <span className="mastery-bar-track" aria-hidden="true">
                <span className="mastery-bar-fill" style={{ width: `${overallPct}%` }} />
              </span>
            </div>
          )}

          {screen === 'workspace' && nodeDetail && (
            <div className="hud-mastery-pill" title="Node Mastery">
              <span className="hud-mastery-label">Mastery</span>
              <span className="hud-mastery-blocks" aria-hidden="true">
                {renderMasteryBlocks(nodeDetail.mastery)}
              </span>
              <span className="hud-mastery-pct">{Math.round(nodeDetail.mastery * 100)}%</span>
            </div>
          )}

          <button
            type="button"
            className={`sm-btn sm-btn--hud${sfxEnabled ? ' sm-btn--active' : ''}`}
            onClick={() => setSfxEnabled((v) => !v)}
            title={sfxEnabled ? 'Mute Audio Feedback' : 'Enable Audio Feedback'}
          >
            {sfxEnabled ? 'SFX On' : 'SFX Off'}
          </button>

          <button
            type="button"
            className={`sm-btn sm-btn--hud${settingsOpen ? ' sm-btn--active' : ''}`}
            onClick={() => setSettingsOpen((open) => !open)}
            aria-label="Open Settings"
            aria-expanded={settingsOpen}
            aria-controls="settings-drawer"
            title="Workstation Settings"
          >
            <span aria-hidden="true">⚙</span>
            <span>Settings</span>
          </button>
        </div>
      </header>

      {phase === 'error' ? (
        <main className="detached-preview sm-workstation-canvas">
          <div className="detached-card">
            <p className="section-kicker">
              {runtimeMode === 'wasm' ? 'WASM CORE BOOT FAULT' : 'IPC FAULT'}
            </p>
            <h2 className="section-title">Could Not Reach Silicon Mind C++20 Core</h2>
            <div className="fault-banner" role="alert">
              {coreError}
            </div>
            {runtimeMode === 'wasm' && (
              <p className="workstation-note">
                In a standalone browser without the native desktop shell, ensure the Emscripten
                engine artifacts are staged in <code>ui/public/wasm/silicon_mind_wasm.*</code> or
                launch <code>build/bin/Release/silicon_mind.exe</code>.
              </p>
            )}
            <button type="button" className="sm-btn sm-btn--exec" onClick={() => void bootstrapCore()}>
              Retry Core Handshake
            </button>
          </div>
        </main>
      ) : screen === 'atlas' ? (
        <ComplexityMap
          mapState={mapState}
          themeKey={theme}
          onOpenNode={(nodeId) => void handleOpenNode(nodeId)}
        />
      ) : (
        <WorkspaceView
          nodeDetail={nodeDetail}
          loadingNode={loadingNode}
          nodeError={nodeError}
          runtimeMode={runtimeMode}
          cppSandboxAvailable={cppSandboxAvailable}
          abi={abi}
          themeKey={theme}
          codeFontSize={codeFontSize}
          activeProfileSlug={activeProfileSlug}
          onCodeFontSizeChange={setCodeFontSize}
          onOpenProfilePopover={() => setProfilePopoverOpen(true)}
          onNavigateNode={(nodeId) => void handleOpenNode(nodeId)}
          onReturnToAtlas={handleReturnToAtlas}
          onExerciseCommitted={() => refreshMapAndNode(activeNodeId)}
        />
      )}

      <SettingsDrawer
        isOpen={settingsOpen}
        theme={theme}
        textures={textures}
        abi={abi}
        sfxEnabled={sfxEnabled}
        sfxVolume={sfxVolume}
        codeFontSize={codeFontSize}
        activeProfileSlug={activeProfileSlug}
        onThemeChange={setTheme}
        onTexturesChange={setTextures}
        onAbiChange={setAbi}
        onSfxEnabledChange={setSfxEnabled}
        onSfxVolumeChange={setSfxVolume}
        onCodeFontSizeChange={setCodeFontSize}
        onExportProfile={handleExportProfile}
        onResetProfile={handleResetProfile}
        onClose={() => setSettingsOpen(false)}
      />
    </div>
  )
}
