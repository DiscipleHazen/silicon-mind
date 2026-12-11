import type { AudioCue } from '../ipc/types'

export type SoundCue = AudioCue | 'step_tick'

class SoundEngine {
  private ctx: AudioContext | null = null
  private enabled = true
  private volume = 0.55

  setEnabled(enabled: boolean): void {
    this.enabled = enabled
  }

  setVolume(volume: number): void {
    this.volume = Math.max(0, Math.min(1, volume))
  }

  private ensureContext(): AudioContext | null {
    if (!this.enabled || this.volume <= 0) {
      return null
    }
    if (typeof window === 'undefined') {
      return null
    }
    const AudioCtx = window.AudioContext
    if (!AudioCtx) {
      return null
    }
    if (!this.ctx) {
      this.ctx = new AudioCtx()
    }
    if (this.ctx.state === 'suspended') {
      void this.ctx.resume()
    }
    return this.ctx
  }

  play(cue: SoundCue): void {
    const ctx = this.ensureContext()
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
    gain.gain.exponentialRampToValueAtTime(Math.max(0.0002, peakGain), startTime + 0.014)
    gain.gain.exponentialRampToValueAtTime(0.0001, startTime + duration)

    osc.connect(gain)
    gain.connect(ctx.destination)

    osc.start(startTime)
    osc.stop(startTime + duration + 0.02)
  }
}

export const soundEngine = new SoundEngine()
