export interface JsonRpcRequest<TParams = Record<string, unknown>> {
  jsonrpc: '2.0'
  id: number
  method: string
  params: TParams
}

export interface JsonRpcErrorObject {
  code: number
  message: string
}

export interface JsonRpcSuccess<TResult> {
  jsonrpc: '2.0'
  id: number | string | null
  result: TResult
}

export interface JsonRpcFailure {
  jsonrpc: '2.0'
  id: number | string | null
  error: JsonRpcErrorObject
}

export type JsonRpcResponse<TResult> = JsonRpcSuccess<TResult> | JsonRpcFailure

export type RuntimeMode = 'desktop' | 'wasm'

export const RPC_ERR_SANDBOX_NOT_AVAILABLE = -32008

export interface SystemCapabilities {
  cpp_sandbox: boolean
}

export interface SystemPingResult {
  status: 'ok'
  engine: string
  version: string
  cpp_standard: number
  runtime: RuntimeMode
  capabilities: SystemCapabilities
}

export interface SandboxCompileResult {
  compiled: boolean
  passed: boolean
  stdout: string
  stderr: string
  snapshots: SystemsLensSnapshot[]
}

// ---------------------------------------------------------------------------
// Local SQLite Profile Types (core/storage/profile_types.hpp)
// ---------------------------------------------------------------------------

export interface ProfileSummary {
  profile_slug: string
  display_name: string
  schema_version: number
  desired_retention: number
  theme: string
  textures_enabled: boolean
  preferences_json: string
  created_at_ms: number
  updated_at_ms: number
  last_opened_at_ms: number
  node_count: number
  card_count: number
  review_count: number
}

export interface ProfileListResult {
  active_profile_slug: string | null
  profiles: ProfileSummary[]
}

export interface ProfileCreateResult {
  profile: ProfileSummary
  selected: boolean
}

export interface ProfileSelectResult {
  active_profile_slug: string
  profile: ProfileSummary
}

export interface ProfileExportResult {
  export_format_version: number
  exported_at_ms: number
  profile_meta: Record<string, unknown>
  node_progress: NodeProgressRecord[]
  fsrs_cards: FsrsCardRecord[]
  review_logs: ReviewLogRecord[]
}

export interface ProfileResetResult {
  reset: boolean
  profile_slug: string
  cleared: {
    node_progress: number
    fsrs_cards: number
    review_logs: number
  }
}

export interface NodeProgressRecord {
  node_id: string
  mastery: number
  attempts: number
  correct_attempts: number
  primer_completed: boolean
  last_practiced_at_ms: number | null
  updated_at_ms: number
}

export interface FsrsCardRecord {
  card_id: string
  node_id: string
  template_id: string
  state: number
  difficulty: number
  stability: number
  reps: number
  lapses: number
  last_review_at_ms: number | null
  due_at_ms: number
  updated_at_ms: number
}

export interface ReviewLogRecord {
  log_id: number
  card_id: string
  node_id: string
  template_id: string
  seed: number
  grade: number
  elapsed_days: number
  scheduled_days: number
  difficulty_before: number
  stability_before: number
  difficulty_after: number
  stability_after: number
  duration_ms: number
  reviewed_at_ms: number
}

// ---------------------------------------------------------------------------
// Complexity Hierarchy Graph & Node Detail Types (core/graph/graph_types.hpp)
// ---------------------------------------------------------------------------

export type EdgeKind = 'prerequisite' | 'bridge'
export type EdgeStatus = 'dim' | 'partial' | 'illuminated'

export interface EvaluatedTier {
  tier: number
  name: string
  color: string
  node_count: number
  ready_node_count: number
  practiced_node_count: number
  mastered_node_count: number
  average_mastery: number
  mastered_ratio: number
  illumination: number
  due_card_count: number
  due_node_count: number
}

export interface EvaluatedSubject {
  id: string
  name: string
  tier: number
  node_count: number
  ready_node_count: number
  mastered_node_count: number
  average_mastery: number
  illumination: number
  due_card_count: number
}

export interface EvaluatedNode {
  id: string
  title: string
  subject: string
  tier: number
  status: string
  has_full_content: boolean
  granularity: string
  estimated_study_minutes: number
  is_fundamental_theorem: boolean
  primary_lens: string | null
  enterable: boolean
  locked: boolean
  mastery: number
  glow: number
  attempts: number
  correct_attempts: number
  primer_completed: boolean
  last_practiced_at_ms: number | null
  prerequisites: string[]
  missing_prerequisites: string[]
  missing_prereq_count: number
  prereqs_satisfied: boolean
  review_primer_recommended: boolean
  card_count: number
  due_card_count: number
  is_due: boolean
  next_due_at_ms: number | null
  min_retrievability: number | null
  bridge_count: number
}

export interface EvaluatedEdge {
  from: string
  to: string
  kind: EdgeKind
  relation: string
  cross_tier: boolean
  cross_subject: boolean
  from_mastery: number
  to_mastery: number
  status: EdgeStatus
  illumination: number
  prerequisite_satisfied: boolean
  both_endpoints_mastered: boolean
}

export interface NodeRecommendation {
  node_id: string
  title: string
  subject: string
  tier: number
  status: string
  has_full_content: boolean
  reason: string
  priority_score: number
  mastery: number
  due_card_count: number
  next_due_at_ms: number | null
  min_retrievability: number | null
  review_primer_recommended: boolean
  missing_prereq_count: number
  enterable: boolean
}

export interface MapSummary {
  total_nodes: number
  ready_nodes: number
  practiced_nodes: number
  mastered_nodes: number
  overall_mastery: number
  overall_illumination: number
  total_due_cards: number
  due_node_count: number
}

export interface MapState {
  version: string
  access_mode: string
  prereq_mastery_threshold: number
  active_profile_slug: string | null
  evaluated_at_ms: number
  summary: MapSummary
  tiers: EvaluatedTier[]
  subjects: EvaluatedSubject[]
  nodes: EvaluatedNode[]
  edges: EvaluatedEdge[]
  bridge_edges: EvaluatedEdge[]
  due_nodes: NodeRecommendation[]
  recommended_nodes: NodeRecommendation[]
  next_recommended_node_id: string | null
}

export interface RelatedPrereqNode {
  node_id: string
  title: string
  subject: string
  tier: number
  mastery: number
  glow: number
  below_threshold: boolean
  enterable: boolean
  relation: string
}

export interface EvaluatedLinkedReviewNode {
  node_id: string
  title: string
  subject: string
  tier: number
  why_it_matters: string
  mastery: number
  below_threshold: boolean
  enterable: boolean
}

export interface EvaluatedReviewPrimer {
  recap_bullets: string[]
  linked_review_nodes: EvaluatedLinkedReviewNode[]
  warmup_template_ids: string[]
}

export interface NodeBridgeDetail {
  direction: 'outgoing' | 'incoming'
  peer_node_id: string
  peer_title: string
  peer_subject: string
  peer_tier: number
  relation: string
  peer_mastery: number
  status: EdgeStatus
  illumination: number
  cross_tier: boolean
  cross_subject: boolean
  both_endpoints_mastered: boolean
  enterable: boolean
}

export interface CppReferenceDef {
  code: string
  big_o_time: string
  big_o_space: string
  explanation: string
}

export interface SystemsMappingDef {
  primary_lens: string
  secondary_lenses: string[]
  hardware_concept: string
  memory_or_cpu_layer: string
}

export interface NodeDetail {
  id: string
  title: string
  subject: string
  subject_name: string
  tier: number
  tier_name: string
  tier_color: string
  status: string
  has_full_content: boolean
  granularity: string
  estimated_study_minutes: number
  is_fundamental_theorem: boolean
  summary: string
  readings_md: string | null
  real_world_examples: string[]
  cpp_reference: CppReferenceDef | null
  systems_mapping: SystemsMappingDef | null
  template_ids: string[]
  active_profile_slug: string | null
  evaluated_at_ms: number
  enterable: boolean
  locked: boolean
  mastery: number
  glow: number
  attempts: number
  correct_attempts: number
  primer_completed: boolean
  last_practiced_at_ms: number | null
  card_count: number
  due_card_count: number
  is_due: boolean
  next_due_at_ms: number | null
  min_retrievability: number | null
  prereq_mastery_threshold: number
  review_primer_recommended: boolean
  missing_prereq_count: number
  prerequisites: RelatedPrereqNode[]
  dependents: RelatedPrereqNode[]
  review_primer: EvaluatedReviewPrimer
  bridge_edges: NodeBridgeDetail[]
}

// ---------------------------------------------------------------------------
// Systems Lens Snapshot Types (content/schema/systems_lens.schema.json)
// ---------------------------------------------------------------------------

export type VisualizerId =
  | 'memory_stack_grid'
  | 'bit_register_viewer'
  | 'cpu_pipeline_asm'
  | 'big_o_plotter'
  | 'graph_tree_canvas'
  | 'math_vector_plane'

export type ZoomLevel = 'vmem' | 'frame' | 'bytes'
export type AbiConvention = 'sysv_amd64' | 'win64'

export interface BitRegisterEntry {
  label: string
  bit_width: number
  encoding?: string
  hex_value: string
  decimal_value?: string
  overflow_flag?: boolean
  highlight_bits?: number[]
}

export interface BitRegisterViewerData {
  registers: BitRegisterEntry[]
}

export interface VmemSegment {
  id:
    | 'kernel'
    | 'stack'
    | 'mmap'
    | 'heap'
    | 'bss'
    | 'data'
    | 'rodata'
    | 'text'
    | 'null_guard'
  label: string
  permissions: string
  growth_direction?: 'down' | 'up' | 'fixed'
  addr_range?: string
  active?: boolean
  slide_out?: boolean
  summary?: string
}

export interface VmemPointerArc {
  from_segment: string
  from_symbol?: string
  to_segment: string
  to_addr?: string
  label: string
  dangling?: boolean
}

export interface ProcessVmemData {
  wx_enforced?: boolean
  aslr_enabled?: boolean
  segments?: VmemSegment[]
  pointer_arcs?: VmemPointerArc[]
}

export interface ContiguousElement {
  index: number
  addr: string
  raw_bytes_le: string
  decoded_value: string
  changed?: boolean
}

export interface StackFrameSlot {
  name: string
  type: string
  offset_expr?: string
  addr: string
  size_bytes: number
  raw_bytes_le?: string
  decoded_value?: string
  changed?: boolean
  selected?: boolean
  points_to?: string
  contiguous_elements?: ContiguousElement[]
}

export interface CallStackFrame {
  fn: string
  status: 'caller_paused' | 'active_running' | 'freed_unzeroed'
  rbp_addr?: string
  rsp_addr?: string
  return_addr?: string
  return_target_fn?: string
  saved_rbp?: string
  shadow_space_bytes?: number
  alignment_padding_bytes?: number
  saved_regs?: string[]
  slots: StackFrameSlot[]
}

export interface CallStackFramesData {
  lifecycle_stage?: 'prologue' | 'active' | 'epilogue'
  registers?: Record<string, string>
  frames?: CallStackFrame[]
}

export interface SystemsLensSnapshot {
  visualizer: VisualizerId
  title: string
  step_index: number
  total_steps: number
  synced_cpp_line?: number
  accent_tier?: number
  zoom_level?: ZoomLevel
  abi?: AbiConvention
  big_o: {
    time: string
    space: string
    ops_executed?: number
    bytes_allocated?: number
  }
  annotation: string
  hardware_callout?: string
  process_vmem?: ProcessVmemData
  call_stack_frames?: CallStackFramesData
  bit_register_viewer?: BitRegisterViewerData
  memory_stack_grid?: Record<string, unknown>
}

// ---------------------------------------------------------------------------
// Exercise Instantiation & Submission Types (core/templates/ + exercise_handlers)
// ---------------------------------------------------------------------------

export type QuestionMode =
  | 'cpp_code'
  | 'math_input'
  | 'mcq'
  | 'visual_interact'
  | 'parsons'
  | 'memory_trace'
  | 'bug_hunt'
  | 'bottleneck_match'
  | 'param_tune'

export interface McqOption {
  id?: string
  label?: string
  text?: string
  code?: string
}

export interface BugHuntPayload {
  cpp_lines: string[]
  language?: string
  selectable_lines?: number[]
}

export interface McqPayload {
  question_type?: string
  options: Array<string | McqOption>
}

export interface InstantiatedExercise {
  template_id: string
  node_id: string
  seed: number
  mode: QuestionMode
  intersection_tags: string[]
  estimated_seconds: number
  difficulty_base: number
  is_review_warmup_friendly: boolean
  parameters: Record<string, unknown>
  prompt_markdown: string
  payload: Record<string, unknown>
  hint_ladder: string[]
  systems_lens: {
    visualizer: VisualizerId
    mode: string
    watch_variables: string[]
    highlight_overflow: boolean
    initial_snapshot: SystemsLensSnapshot | null
  }
  initial_snapshot: SystemsLensSnapshot | null
}

export type AudioCue = 'correct_chime' | 'mastery_chime' | 'incorrect_thud'

export interface ExerciseSubmitResult {
  template_id: string
  node_id: string
  seed: number
  mode: QuestionMode
  correct: boolean
  feedback: string
  solution_explanation_md: string
  details: Record<string, unknown>
  grade: number
  retrievability_before: number
  audio_cue: AudioCue
  fsrs_card: FsrsCardRecord
  review_log: ReviewLogRecord
  node_progress: NodeProgressRecord
  updated_map_glow: {
    node_id: string
    mastery: number
    glow: number
    tier: number
    tier_illumination: number
    overall_mastery: number
    overall_illumination: number
    summary: MapSummary
  }
  initial_snapshot: SystemsLensSnapshot | null
  reveal_steps: SystemsLensSnapshot[]
  systems_lens_snapshot: SystemsLensSnapshot | null
}

export interface EmscriptenFs {
  mkdir: (path: string) => void
  mount: (type: unknown, opts: Record<string, unknown>, mountpoint: string) => void
  syncfs: (populate: boolean, callback: (err?: unknown) => void) => void
  analyzePath?: (path: string) => { exists: boolean }
}

export interface SiliconMindWasmModule {
  FS: EmscriptenFs
  IDBFS: unknown
  init_engine: (profilesDir: string, contentDir: string) => void
  dispatch_rpc: (rawRequest: string) => string
}

export type CreateSiliconMindModuleFn = (options?: {
  locateFile?: (path: string, prefix?: string) => string
}) => Promise<SiliconMindWasmModule>

declare global {
  interface Window {
    silicon_mind_rpc?: (request: JsonRpcRequest<unknown>) => Promise<unknown>
  }
}
