import katex from 'katex'
import 'katex/dist/katex.min.css'
import type { ReactNode } from 'react'

export interface MathMarkdownProps {
  text: string
  className?: string
  inline?: boolean
}

function renderKatexHtml(expr: string, displayMode: boolean): string {
  return katex.renderToString(expr.trim(), {
    displayMode,
    throwOnError: false,
    strict: false,
    trust: false,
  })
}

function renderInlineFormatting(segment: string, keyPrefix: string): ReactNode[] {
  const out: ReactNode[] = []
  // Match inline code (`...`), bold (**...**), or italic (*...*)
  const pattern = /(`[^`]+`|\*\*[^*]+\*\*|\*[^*]+\*)/g
  let lastIndex = 0
  let match: RegExpExecArray | null = pattern.exec(segment)
  let tokenIdx = 0

  while (match !== null) {
    if (match.index > lastIndex) {
      out.push(segment.slice(lastIndex, match.index))
    }

    const token = match[0]
    if (token.startsWith('`') && token.endsWith('`')) {
      out.push(
        <code key={`${keyPrefix}-c-${tokenIdx++}`} className="sm-inline-code">
          {token.slice(1, -1)}
        </code>,
      )
    } else if (token.startsWith('**') && token.endsWith('**')) {
      out.push(
        <strong key={`${keyPrefix}-b-${tokenIdx++}`}>
          {renderInlineFormatting(token.slice(2, -2), `${keyPrefix}-b-${tokenIdx}`)}
        </strong>,
      )
    } else if (token.startsWith('*') && token.endsWith('*')) {
      out.push(
        <em key={`${keyPrefix}-i-${tokenIdx++}`}>
          {token.slice(1, -1)}
        </em>,
      )
    } else {
      out.push(token)
    }

    lastIndex = match.index + token.length
    match = pattern.exec(segment)
  }

  if (lastIndex < segment.length) {
    out.push(segment.slice(lastIndex))
  }

  return out
}

function renderLineWithMath(line: string, keyPrefix: string): ReactNode[] {
  const nodes: ReactNode[] = []
  // Match display math ($$...$$) or inline math ($...$) while avoiding code spans
  const pattern = /(\$\$[\s\S]+?\$\$|`[^`]+`|\$(?:\\.|[^$\\])+\$)/g
  let lastIndex = 0
  let match: RegExpExecArray | null = pattern.exec(line)
  let idx = 0

  while (match !== null) {
    if (match.index > lastIndex) {
      nodes.push(...renderInlineFormatting(line.slice(lastIndex, match.index), `${keyPrefix}-t-${idx++}`))
    }

    const token = match[0]
    if (token.startsWith('`') && token.endsWith('`')) {
      nodes.push(
        <code key={`${keyPrefix}-code-${idx++}`} className="sm-inline-code">
          {token.slice(1, -1)}
        </code>,
      )
    } else if (token.startsWith('$$') && token.endsWith('$$')) {
      const html = renderKatexHtml(token.slice(2, -2), true)
      nodes.push(
        <span
          key={`${keyPrefix}-dm-${idx++}`}
          className="sm-math-display"
          dangerouslySetInnerHTML={{ __html: html }}
        />,
      )
    } else if (token.startsWith('$') && token.endsWith('$')) {
      const html = renderKatexHtml(token.slice(1, -1), false)
      nodes.push(
        <span
          key={`${keyPrefix}-im-${idx++}`}
          className="sm-math-inline"
          dangerouslySetInnerHTML={{ __html: html }}
        />,
      )
    } else {
      nodes.push(token)
    }

    lastIndex = match.index + token.length
    match = pattern.exec(line)
  }

  if (lastIndex < line.length) {
    nodes.push(...renderInlineFormatting(line.slice(lastIndex), `${keyPrefix}-tail-${idx++}`))
  }

  return nodes
}

export function MathMarkdown({ text, className, inline = false }: MathMarkdownProps) {
  if (inline) {
    return <span className={className}>{renderLineWithMath(text, 'inline')}</span>
  }

  const blocks = text.split(/\n{2,}/)

  return (
    <div className={className ? `sm-markdown ${className}` : 'sm-markdown'}>
      {blocks.map((block, blockIdx) => {
        const lines = block
          .split('\n')
          .map((l) => l.trimEnd())
          .filter((l) => l.trim().length > 0)

        if (lines.length === 0) {
          return null
        }

        const isBulletList = lines.every((l) => /^[-*]\s+/.test(l.trim()))
        if (isBulletList) {
          return (
            <ul key={`b-${blockIdx}`} className="sm-md-list">
              {lines.map((l, liIdx) => (
                <li key={`li-${blockIdx}-${liIdx}`}>
                  {renderLineWithMath(l.trim().replace(/^[-*]\s+/, ''), `li-${blockIdx}-${liIdx}`)}
                </li>
              ))}
            </ul>
          )
        }

        const isOrderedList = lines.every((l) => /^\d+\.\s+/.test(l.trim()))
        if (isOrderedList) {
          return (
            <ol key={`b-${blockIdx}`} className="sm-md-list">
              {lines.map((l, liIdx) => (
                <li key={`ol-${blockIdx}-${liIdx}`}>
                  {renderLineWithMath(l.trim().replace(/^\d+\.\s+/, ''), `ol-${blockIdx}-${liIdx}`)}
                </li>
              ))}
            </ol>
          )
        }

        return (
          <p key={`b-${blockIdx}`} className="sm-md-para">
            {lines.map((l, lineIdx) => (
              <span key={`l-${blockIdx}-${lineIdx}`}>
                {lineIdx > 0 && <br />}
                {renderLineWithMath(l, `p-${blockIdx}-${lineIdx}`)}
              </span>
            ))}
          </p>
        )
      })}
    </div>
  )
}
