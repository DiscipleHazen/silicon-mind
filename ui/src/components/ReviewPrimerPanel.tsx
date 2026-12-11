import type { NodeDetail } from '../ipc/types'
import { MathMarkdown } from './MathMarkdown'

export interface ReviewPrimerPanelProps {
  node: NodeDetail
  mode: 'banner' | 'full'
  isOpen?: boolean
  onToggleOpen?: () => void
  onNavigateNode: (nodeId: string) => void
}

export function ReviewPrimerPanel({
  node,
  mode,
  isOpen = false,
  onToggleOpen,
  onNavigateNode,
}: ReviewPrimerPanelProps) {
  const thresholdPct = Math.round(node.prereq_mastery_threshold * 100)
  const hasContent =
    node.review_primer.recap_bullets.length > 0 ||
    node.review_primer.linked_review_nodes.length > 0 ||
    node.prerequisites.length > 0

  if (!hasContent) {
    return null
  }

  if (mode === 'banner') {
    return (
      <div
        className={`primer-banner${node.review_primer_recommended ? ' primer-banner--recommended' : ''}`}
      >
        <div className="primer-banner-head">
          <div className="primer-banner-title-row">
            <span className="primer-tag">
              {node.review_primer_recommended ? 'REVIEW PRIMER RECOMMENDED' : 'REVIEW PRIMER'}
            </span>
            <span className="primer-banner-summary">
              {node.review_primer_recommended
                ? `${node.missing_prereq_count} prerequisite(s) below ${thresholdPct}% mastery — quick recap available anytime.`
                : 'Quick prerequisite recap & linked foundation nodes.'}
            </span>
          </div>

          <button
            type="button"
            className="sm-btn"
            aria-expanded={isOpen}
            onClick={onToggleOpen}
          >
            {isOpen ? 'Hide Primer ▲' : 'Show Primer ▼'}
          </button>
        </div>

        {isOpen && (
          <div className="primer-banner-body">
            <ul className="primer-bullets">
              {node.review_primer.recap_bullets.map((bullet, idx) => (
                <li key={idx}>
                  <MathMarkdown text={bullet} inline />
                </li>
              ))}
            </ul>

            {node.review_primer.linked_review_nodes.length > 0 && (
              <div className="primer-links-row">
                {node.review_primer.linked_review_nodes.map((link) => (
                  <button
                    key={link.node_id}
                    type="button"
                    className="primer-link-chip"
                    onClick={() => onNavigateNode(link.node_id)}
                  >
                    <span className="primer-link-title">{link.title}</span>
                    <span
                      className={`primer-link-pct${link.below_threshold ? ' primer-link-pct--warn' : ''}`}
                    >
                      {Math.round(link.mastery * 100)}% →
                    </span>
                  </button>
                ))}
              </div>
            )}
          </div>
        )}
      </div>
    )
  }

  return (
    <div className="pane-section">
      <div className="primer-full-header">
        <div>
          <p className="section-kicker">COLLEGE-STYLE PREREQUISITE REFRESHER</p>
          <h2 className="section-title">Review Primer — {node.title}</h2>
        </div>
        <span className="primer-threshold-pill">Target Prereq Mastery: {thresholdPct}%</span>
      </div>

      <div className="primer-card">
        <h3 className="sub-heading">Concept Recap</h3>
        <ul className="primer-bullets">
          {node.review_primer.recap_bullets.map((bullet, idx) => (
            <li key={idx}>
              <MathMarkdown text={bullet} inline />
            </li>
          ))}
        </ul>
      </div>

      {node.prerequisites.length > 0 && (
        <div className="primer-card">
          <h3 className="sub-heading">Direct Prerequisites (Open-Access Deep Links)</h3>
          <div className="primer-node-grid">
            {node.prerequisites.map((pr) => (
              <button
                key={pr.node_id}
                type="button"
                className="primer-node-card"
                onClick={() => onNavigateNode(pr.node_id)}
              >
                <div className="primer-node-card-head">
                  <span className="primer-node-card-title">{pr.title}</span>
                  <span
                    className={`primer-link-pct${pr.below_threshold ? ' primer-link-pct--warn' : ''}`}
                  >
                    {Math.round(pr.mastery * 100)}%
                  </span>
                </div>
                <span className="primer-node-card-rel">{pr.relation || pr.subject}</span>
              </button>
            ))}
          </div>
        </div>
      )}

      {node.review_primer.linked_review_nodes.length > 0 && (
        <div className="primer-card">
          <h3 className="sub-heading">Linked Foundations &amp; Why They Matter</h3>
          <div className="primer-node-grid">
            {node.review_primer.linked_review_nodes.map((link) => (
              <button
                key={link.node_id}
                type="button"
                className="primer-node-card"
                onClick={() => onNavigateNode(link.node_id)}
              >
                <div className="primer-node-card-head">
                  <span className="primer-node-card-title">{link.title}</span>
                  <span
                    className={`primer-link-pct${link.below_threshold ? ' primer-link-pct--warn' : ''}`}
                  >
                    {Math.round(link.mastery * 100)}% →
                  </span>
                </div>
                <span className="primer-node-card-rel">{link.why_it_matters}</span>
              </button>
            ))}
          </div>
        </div>
      )}

      {node.bridge_edges.length > 0 && (
        <div className="primer-card">
          <h3 className="sub-heading">Cross-Subject Bridges</h3>
          <div className="primer-node-grid">
            {node.bridge_edges.map((b) => (
              <button
                key={`${b.direction}-${b.peer_node_id}`}
                type="button"
                className="primer-node-card"
                onClick={() => onNavigateNode(b.peer_node_id)}
              >
                <div className="primer-node-card-head">
                  <span className="primer-node-card-title">
                    {b.direction === 'outgoing' ? '→ ' : '← '}
                    {b.peer_title}
                  </span>
                  <span className="primer-link-pct">{Math.round(b.peer_mastery * 100)}%</span>
                </div>
                <span className="primer-node-card-rel">{b.relation}</span>
              </button>
            ))}
          </div>
        </div>
      )}
    </div>
  )
}
