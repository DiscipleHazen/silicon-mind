import type { AudioCue } from '../ipc/types'

export type SoundCue = AudioCue | 'step_tick'

// Warm pentatonic/major-9th pitch mapping across Complexity Tiers 0..5
const TIER_HOVER_FREQS: readonly number[] = [
  523.25, // Tier 0: C5
  587.33, // Tier 1: D5
  659.25, // Tier 2: E5
  783.99, // Tier 3: G5
  880.0,  // Tier 4: A5
  1046.5, // Tier 5: C6
]

const HOVER_THROTTLE_MS = 70

class SoundEngine {
  private ctx: AudioContext | null = null
  private enabled = true
  private volume = 0.55
  private gestureUnlocked = false
  private unlockListenersBound = false
  private lastHoverAtMs = 0
  private lastHoverKey: string | null = null

  constructor() {
    this.bindUnlockListeners()
  }

  private bindUnlockListeners(): void {
    if (this.unlockListenersBound || typeof window === 'undefined') {
      return
    }
    this.unlockListenersBound = true

    const handleGesture = () => {
      this.gestureUnlocked = true
      if (this.ctx && this.ctx.state === 'suspended') {
        void this.ctx.resume().catch(() => {
          // Ignore browser autoplay rejection if gesture wasn't sufficient
        })
      }
      window.removeEventListener('pointerdown', handleGesture, true)
      window.removeEventListener('keydown', handleGesture, true)
      window.removeEventListener('touchstart', handleGesture, true)
    }

    window.addEventListener('pointerdown', handleGesture, { capture: true, passive: true })
    window.addEventListener('keydown', handleGesture, { capture: true, passive: true })
    window.addEventListener('touchstart', handleGesture, { capture: true, passive: true })
  }

  setEnabled(enabled: boolean): void {
    this.enabled = enabled
  }

  setVolume(volume: number): void {
    this.volume = Math.max(0, Math.min(1, volume))
  }

  private ensureContext(requireUnlockedGesture = false): AudioContext | null {
    if (!this.enabled || this.volume <= 0) {
      return null
    }
    if (typeof window === 'undefined') {
      return null
    }
    if (requireUnlockedGesture && !this.gestureUnlocked && (!this.ctx || this.ctx.state !== 'running')) {
      return null
    }
    const AudioCtx = window.AudioContext
    if (!AudioCtx) {
      return null
    }
    if (!this.ctx) {
      try {
        this.ctx = new AudioCtx()
      } catch {
        return null
      }
    }
    if (this.ctx.state === 'suspended') {
      if (requireUnlockedGesture && !this.gestureUnlocked) {
        return null
      }
      void this.ctx.resume().catch(() => {
        // Safely swallow autoplay guard errors
      })
    }
    return this.ctx
  }

  /**
   * Plays a crisp, studio-toy Pixar-style hover chime pitch-mapped gently by Complexity Tier.
   * Throttled and deduplicated so rapid pointer sweeps never spam audio.
   */
  playHoverChime(tier: number, nodeKey?: string): void {
    const nowMs = typeof performance !== 'undefined' ? performance.now() : Date.now()
    if (nodeKey && nodeKey === this.lastHoverKey && nowMs - this.lastHoverAtMs < 240) {
      return
    }
    if (nowMs - this.lastHoverAtMs < HOVER_THROTTLE_MS) {
      return
    }

    const ctx = this.ensureContext(true)
    if (!ctx || ctx.state !== 'running') {
      return
    }

    this.lastHoverAtMs = nowMs
    this.lastHoverKey = nodeKey ?? null

    const clampedTier = Math.max(0, Math.min(TIER_HOVER_FREQS.length - 1, Math.round(tier)))
    const baseFreq = TIER_HOVER_FREQS[clampedTier]
    const now = ctx.currentTime
    const gainScale = this.volume * 0.14

    // Warm bell fundamental + soft octave shimmer
    this.playTone(ctx, baseFreq, 'sine', now, 0.11, gainScale)
    this.playTone(ctx, baseFreq * 1.5, 'triangle', now + 0.012, 0.075, gainScale * 0.38)
  }

  resetHoverKey(): void {
    this.lastHoverKey = null
  }

  /**
   * Satisfying tactile mechanical click + gentle harmonic confirm chime when selecting/opening a chip.
   */
  playNodeClick(tier: number, enter = false): void {
    this.gestureUnlocked = true
    const ctx = this.ensureContext(false)
    if (!ctx) {
      return
    }

    const clampedTier = Math.max(0, Math.min(TIER_HOVER_FREQS.length - 1, Math.round(tier)))
    const baseFreq = TIER_HOVER_FREQS[clampedTier]
    const now = ctx.currentTime
    const gainScale = this.volume * 0.2

    // Crisp mechanical switch transient
    this.playPitchDrop(ctx, 1450, 420, 'triangle', now, 0.022, gainScale * 0.55)
    // Tactile tonal confirmation
    this.playTone(ctx, baseFreq, 'sine', now + 0.012, 0.13, gainScale * 0.85)
    if (enter) {
      this.playTone(ctx, baseFreq * 1.25, 'triangle', now + 0.065, 0.18, gainScale * 0.75)
    }
  }

  play(cue: SoundCue): void {
    this.gestureUnlocked = true
    const ctx = this.ensureContext(false)
    if (!ctx) {
      return
    }

    const now = ctx.currentTime
    const gainScale = this.volume * 0.24

    if (cue === 'step_tick') {
      this.playTone(ctx, 640, 'triangle', now, 0.04, gainScale * 0.45)
      return
    }

    if (cue === 'incorrect_thud') {
      this.playTone(ctx, 165, 'triangle', now, 0.14, gainScale * 0.9)
      this.playTone(ctx, 128, 'sine', now + 0.05, 0.18, gainScale * 0.75)
      return
    }

    if (cue === 'correct_chime') {
      // Crisp ascending triad (C5 -> E5 -> G5)
      this.playTone(ctx, 523.25, 'sine', now, 0.16, gainScale)
      this.playTone(ctx, 659.25, 'sine', now + 0.075, 0.18, gainScale * 0.95)
      this.playTone(ctx, 783.99, 'triangle', now + 0.15, 0.28, gainScale * 0.85)
      return
    }

    if (cue === 'mastery_chime') {
      // Resonant mastery arpeggio (C5 -> E5 -> G5 -> C6)
      this.playTone(ctx, 523.25, 'sine', now, 0.22, gainScale)
      this.playTone(ctx, 659.25, 'sine', now + 0.07, 0.24, gainScale)
      this.playTone(ctx, 783.99, 'triangle', now + 0.14, 0.28, gainScale * 0.95)
      this.playTone(ctx, 1046.5, 'sine', now + 0.21, 0.42, gainScale * 0.9)
    }
  }

  private playTone(
    ctx: AudioContext,
    freq: number,
    type: OscillatorType,
    startTime: number,
    duration: number,
    peakGain: number,
  ): void {
    const osc = ctx.createOscillator()
    const gain = ctx.createGain()

    osc.type = type
    osc.frequency.setValueAtTime(freq, startTime)

    gain.gain.setValueAtTime(0.0001, startTime)
    gain.gain.exponentialRampToValueAtTime(Math.max(0.0002, peakGain), startTime + 0.012)
    gain.gain.exponentialRampToValueAtTime(0.0001, startTime + duration)

    osc.connect(gain)
    gain.connect(ctx.destination)

    osc.start(startTime)
    osc.stop(startTime + duration + 0.025)
  }

  private playPitchDrop(
    ctx: AudioContext,
    startFreq: number,
    endFreq: number,
    type: OscillatorType,
    startTime: number,
    duration: number,
    peakGain: number,
  ): void {
    const osc = ctx.createOscillator()
    const gain = ctx.createGain()

    osc.type = type
    osc.frequency.setValueAtTime(startFreq, startTime)
    osc.frequency.exponentialRampToValueAtTime(Math.max(40, endFreq), startTime + duration)

    gain.gain.setValueAtTime(0.0001, startTime)
    gain.gain.exponentialRampToValueAtTime(Math.max(0.0002, peakGain), startTime + 0.004)
    gain.gain.exponentialRampToValueAtTime(0.0001, startTime + duration)

    osc.connect(gain)
    gain.connect(ctx.destination)

    osc.start(startTime)
    osc.stop(startTime + duration + 0.015)
  }
}

export const soundEngine = new SoundEngine()
