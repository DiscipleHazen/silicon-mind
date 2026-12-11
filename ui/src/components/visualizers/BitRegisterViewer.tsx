import { useMemo, useState } from 'react'
import type { BitRegisterEntry, SystemsLensSnapshot } from '../../ipc/types'

export interface BitRegisterViewerProps {
  snapshot: SystemsLensSnapshot
  previousSnapshot: SystemsLensSnapshot | null
  selectedKey: string | null
  onSelectKey: (key: string) => void
}

function parseHexToBigInt(hex: string): bigint {
  const cleaned = hex.trim().replace(/^0x/i, '').replace(/[^0-9a-fA-F]/g, '')
  if (cleaned.length === 0) {
    return 0n
  }
  try {
    return BigInt(`0x${cleaned}`)
  } catch {
    return 0n
  }
}

function extractBits(value: bigint, width: number): number[] {
  const bits: number[] = new Array(width)
  for (let i = 0; i < width; i++) {
    bits[i] = Number((value >> BigInt(i)) & 1n)
  }
  return bits
}

function byteHex(value: bigint, byteIndex: number): string {
  const byteVal = Number((value >> BigInt(byteIndex * 8)) & 0xffn)
  return byteVal.toString(16).toUpperCase().padStart(2, '0')
}

export function BitRegisterViewer({
  snapshot,
  previousSnapshot,
  selectedKey,
  onSelectKey,
}: BitRegisterViewerProps) {
  const [inspectedBit, setInspectedBit] = useState<{ regIdx: number; bitIdx: number } | null>(null)

  const registers: BitRegisterEntry[] = useMemo(() => {
    return snapshot.bit_register_viewer?.registers ?? []
  }, [snapshot])

  const prevRegisters: BitRegisterEntry[] = useMemo(() => {
    return previousSnapshot?.bit_register_viewer?.registers ?? []
  }, [previousSnapshot])

  if (registers.length === 0) {
    return (
      <div className="lens-empty">
        <p>No register bit fields attached to this step.</p>
      </div>
    )
  }

  return (
    <div className="bit-viewer">
      {registers.map((reg, regIdx) => {
        const width = Math.max(8, Math.min(64, reg.bit_width || 64))
        const value = parseHexToBigInt(reg.hex_value)
        const bits = extractBits(value, width)

        const prevReg = prevRegisters[regIdx] ?? null
        const prevValue = prevReg ? parseHexToBigInt(prevReg.hex_value) : null
        const prevBits = prevValue !== null ? extractBits(prevValue, width) : null

        const highlightSet = new Set<number>(reg.highlight_bits ?? [])
        const byteCount = Math.ceil(width / 8)
        const isOverflow = Boolean(reg.overflow_flag)
        const regKey = `reg:${regIdx}`
        const isRegSelected = selectedKey === regKey

        // Count bits changed from previous step
        let changedCount = 0
        if (prevBits) {
          for (let i = 0; i < width; i++) {
            if (bits[i] !== prevBits[i]) {
              changedCount++
            }
          }
        }

        const activeBit =
          inspectedBit && inspectedBit.regIdx === regIdx ? inspectedBit.bitIdx : null

        return (
          <div
            key={`${reg.label}-${regIdx}`}
            className={`bit-reg-card${isOverflow ? ' bit-reg-card--fault' : ''}${isRegSelected ? ' bit-reg-card--selected' : ''}`}
            onClick={() => onSelectKey(regKey)}
          >
            <div className="bit-reg-head">
              <div className="bit-reg-title-group">
                <span className="bit-reg-label">{reg.label}</span>
                <span className="bit-reg-width">
                  {width}-bit · {reg.encoding ?? 'unsigned'}
                </span>
              </div>

              <div className="bit-alu-flags" aria-label="CPU ALU Flags">
                <span
                  className={`alu-flag${isOverflow ? ' alu-flag--fault' : ''}`}
                  title="Carry Flag (unsigned wraparound)"
                >
                  CF={isOverflow ? '1' : '0'}
                </span>
                <span
                  className={`alu-flag${isOverflow ? ' alu-flag--fault' : ''}`}
                  title="Overflow Flag"
                >
                  OF={isOverflow ? '1' : '0'}
                </span>
                <span
                  className={`alu-flag${value === 0n ? ' alu-flag--exec' : ''}`}
                  title="Zero Flag"
                >
                  ZF={value === 0n ? '1' : '0'}
                </span>
              </div>
            </div>

            <div className="bit-readout-strip">
              <div className="bit-readout-cell">
                <span className="bit-readout-k">HEX</span>
                <code className={isOverflow ? 'bit-readout-v bit-readout-v--fault' : 'bit-readout-v'}>
                  {reg.hex_value}
                </code>
              </div>
              <div className="bit-readout-cell">
                <span className="bit-readout-k">DECIMAL</span>
                <code className="bit-readout-v">{reg.decimal_value ?? value.toString(10)}</code>
              </div>
              {changedCount > 0 && (
                <div className="bit-readout-cell bit-readout-cell--diff">
                  <span className="bit-readout-k">FLIPPED</span>
                  <code className="bit-readout-v bit-readout-v--exec">{changedCount} bits</code>
                </div>
              )}
            </div>

            {isOverflow && (
              <div className="bit-overflow-strip" role="status">
                CARRY-OUT WRAPAROUND: High bits discarded modulo 2^{width} (silent unsigned wrap in
                C++).
              </div>
            )}

            {/* Byte-lane bit grid (MSB byte at top -> LSB byte at bottom) */}
            <div className="bit-lanes" role="group" aria-label={`${reg.label} bit lanes`}>
              {Array.from({ length: byteCount }, (_, idx) => {
                const byteIdx = byteCount - 1 - idx
                const hiBit = Math.min(width - 1, byteIdx * 8 + 7)
                const loBit = byteIdx * 8

                return (
                  <div key={byteIdx} className="bit-lane-row">
                    <div className="bit-lane-meta">
                      <span className="bit-lane-tag">B{byteIdx}</span>
                      <span className="bit-lane-hex">0x{byteHex(value, byteIdx)}</span>
                    </div>

                    <div className="bit-lane-cells">
                      {Array.from({ length: 8 }, (_, offset) => {
                        const bitIdx = byteIdx * 8 + (7 - offset)
                        if (bitIdx >= width) {
                          return <span key={offset} className="bit-cell bit-cell--empty" />
                        }
                        const bitVal = bits[bitIdx]
                        const isChanged = prevBits !== null && prevBits[bitIdx] !== bitVal
                        const isHighlighted = highlightSet.has(bitIdx)
                        const isActive = activeBit === bitIdx

                        const cellClasses = [
                          'bit-cell',
                          bitVal === 1 ? 'bit-cell--one' : 'bit-cell--zero',
                          isChanged ? 'bit-cell--changed' : '',
                          isHighlighted ? 'bit-cell--hl' : '',
                          isOverflow && isHighlighted ? 'bit-cell--fault' : '',
                          isActive ? 'bit-cell--active' : '',
                        ]
                          .filter(Boolean)
                          .join(' ')

                        return (
                          <button
                            key={bitIdx}
                            type="button"
                            className={cellClasses}
                            title={`Bit ${bitIdx} = ${bitVal} (weight 2^${bitIdx})`}
                            onClick={(e) => {
                              e.stopPropagation()
                              setInspectedBit({ regIdx, bitIdx })
                              onSelectKey(`bit:${regIdx}:${bitIdx}`)
                            }}
                          >
                            <span className="bit-cell-idx">{bitIdx}</span>
                            <span className="bit-cell-val">{bitVal}</span>
                          </button>
                        )
                      })}
                    </div>

                    <span className="bit-lane-range">
                      [{hiBit}:{loBit}]
                    </span>
                  </div>
                )
              })}
            </div>

            {activeBit !== null && (
              <div className="bit-inspect-bar">
                <span>
                  BIT <strong>#{activeBit}</strong> = <code>{bits[activeBit]}</code>
                </span>
                <span>
                  Weight: <code>2^{activeBit}</code> = <code>{(1n << BigInt(activeBit)).toString()}</code>
                </span>
                <span>
                  Byte lane: <code>B{Math.floor(activeBit / 8)}</code>
                </span>
              </div>
            )}
          </div>
        )
      })}
    </div>
  )
}
