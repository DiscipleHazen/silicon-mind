import type {
  CreateSiliconMindModuleFn,
  EmscriptenFs,
  ExerciseSubmitResult,
  InstantiatedExercise,
  JsonRpcRequest,
  JsonRpcResponse,
  JsonRpcSuccess,
  MapState,
  NodeDetail,
  ProfileCreateResult,
  ProfileExportResult,
  ProfileListResult,
  ProfileResetResult,
  ProfileSelectResult,
  RuntimeMode,
  SandboxCompileResult,
  SiliconMindWasmModule,
  SystemPingResult,
} from './types'

let nextRequestId = 1

const WASM_PROFILES_DIR = '/profiles'
const WASM_CONTENT_DIR = '/content'

const MUTATING_RPC_METHODS = new Set<string>([
  'profile.create',
  'profile.select',
  'profile.reset',
  'exercise.submit',
])

let wasmModulePromise: Promise<SiliconMindWasmModule> | null = null
let idbfsFlushChain: Promise<void> = Promise.resolve()

export class RpcError extends Error {
  readonly code: number

  constructor(code: number, message: string) {
    super(message)
    this.name = 'RpcError'
    this.code = code
  }
}

export function isNativeBridgeAvailable(): boolean {
  return typeof window !== 'undefined' && typeof window.silicon_mind_rpc === 'function'
}

export function getRuntimeMode(): RuntimeMode {
  return isNativeBridgeAvailable() ? 'desktop' : 'wasm'
}

function resolveWasmAssetUrl(assetPath: string): string {
  const baseHref = new URL(import.meta.env.BASE_URL || './', window.location.href)
  const normalized = assetPath.replace(/^\.?\//, '')
  const relativePath = normalized.startsWith('wasm/') ? normalized : `wasm/${normalized}`
  return new URL(relativePath, baseHref).href
}

function syncIdbfs(fs: EmscriptenFs, populate: boolean): Promise<void> {
  return new Promise<void>((resolve, reject) => {
    fs.syncfs(populate, (err?: unknown) => {
      if (err) {
        reject(err instanceof Error ? err : new Error(String(err)))
        return
      }
      resolve()
    })
  })
}

function ensureDirectory(fs: EmscriptenFs, dirPath: string): void {
  if (fs.analyzePath?.(dirPath).exists) {
    return
  }
  try {
    fs.mkdir(dirPath)
  } catch (err) {
    const maybeErr = err as { code?: string; errno?: number } | null
    if (maybeErr?.code === 'EEXIST' || maybeErr?.errno === 20) {
      return
    }
    if (fs.analyzePath?.(dirPath).exists) {
      return
    }
    throw err
  }
}

function queueIdbfsFlush(fs: EmscriptenFs): Promise<void> {
  idbfsFlushChain = idbfsFlushChain
    .catch(() => undefined)
    .then(() => syncIdbfs(fs, false))
  return idbfsFlushChain
}

async function getWasmModule(): Promise<SiliconMindWasmModule> {
  if (!wasmModulePromise) {
    wasmModulePromise = (async () => {
      const moduleUrl = resolveWasmAssetUrl('silicon_mind_wasm.js')
      const imported = (await import(/* @vite-ignore */ moduleUrl)) as {
        default?: CreateSiliconMindModuleFn
        createSiliconMindModule?: CreateSiliconMindModuleFn
      }
      const factory = imported.default ?? imported.createSiliconMindModule
      if (typeof factory !== 'function') {
        throw new RpcError(
          -32000,
          `Emscripten factory createSiliconMindModule not found at ${moduleUrl}.`,
        )
      }

      const mod = await factory({
        locateFile: (path: string) => resolveWasmAssetUrl(path),
      })

      ensureDirectory(mod.FS, WASM_PROFILES_DIR)
      mod.FS.mount(mod.IDBFS, {}, WASM_PROFILES_DIR)
      await syncIdbfs(mod.FS, true)
      mod.init_engine(WASM_PROFILES_DIR, WASM_CONTENT_DIR)
      return mod
    })().catch((err) => {
      wasmModulePromise = null
      if (err instanceof RpcError) {
        throw err
      }
      throw new RpcError(
        -32000,
        `Failed to initialize Silicon Mind WebAssembly engine: ${err instanceof Error ? err.message : String(err)}`,
      )
    })
  }
  return wasmModulePromise
}

export async function rpcCall<TParams extends Record<string, unknown>, TResult>(
  method: string,
  params: TParams,
): Promise<{
  response: JsonRpcSuccess<TResult>
  latencyMs: number
}> {
  const request: JsonRpcRequest<TParams> = {
    jsonrpc: '2.0',
    id: nextRequestId++,
    method,
    params,
  }

  const start = performance.now()
  let raw: unknown

  if (isNativeBridgeAvailable() && window.silicon_mind_rpc) {
    raw = await window.silicon_mind_rpc(request)
  } else {
    const mod = await getWasmModule()
    raw = mod.dispatch_rpc(JSON.stringify(request))
    if (MUTATING_RPC_METHODS.has(method)) {
      await queueIdbfsFlush(mod.FS)
    }
  }

  const latencyMs = performance.now() - start

  const parsed: JsonRpcResponse<TResult> =
    typeof raw === 'string'
      ? (JSON.parse(raw) as JsonRpcResponse<TResult>)
      : (raw as JsonRpcResponse<TResult>)

  if ('error' in parsed) {
    throw new RpcError(parsed.error.code, parsed.error.message)
  }

  return {
    response: parsed,
    latencyMs,
  }
}

export async function pingCore(): Promise<{
  result: SystemPingResult
  latencyMs: number
  rawResponse: JsonRpcSuccess<SystemPingResult>
}> {
  const { response, latencyMs } = await rpcCall<Record<string, never>, SystemPingResult>(
    'system.ping',
    {},
  )
  return {
    result: response.result,
    latencyMs,
    rawResponse: response,
  }
}

export async function listProfiles(): Promise<ProfileListResult> {
  const { response } = await rpcCall<Record<string, never>, ProfileListResult>('profile.list', {})
  return response.result
}

export async function createProfile(params: {
  display_name: string
  profile_slug?: string
  desired_retention?: number
  select?: boolean
}): Promise<ProfileCreateResult> {
  const { response } = await rpcCall<typeof params, ProfileCreateResult>('profile.create', params)
  return response.result
}

export async function selectProfile(profile_slug: string): Promise<ProfileSelectResult> {
  const { response } = await rpcCall<{ profile_slug: string }, ProfileSelectResult>(
    'profile.select',
    { profile_slug },
  )
  return response.result
}

export async function exportProfileJson(profile_slug?: string): Promise<ProfileExportResult> {
  const params = profile_slug ? { profile_slug } : {}
  const { response } = await rpcCall<typeof params, ProfileExportResult>(
    'profile.export_json',
    params,
  )
  return response.result
}

export async function resetProfile(
  confirm_token: string,
  profile_slug?: string,
): Promise<ProfileResetResult> {
  const params = profile_slug ? { confirm_token, profile_slug } : { confirm_token }
  const { response } = await rpcCall<typeof params, ProfileResetResult>('profile.reset', params)
  return response.result
}

export async function getMapState(now_ms?: number): Promise<MapState> {
  const params = typeof now_ms === 'number' ? { now_ms } : {}
  const { response } = await rpcCall<typeof params, MapState>('graph.get_map_state', params)
  return response.result
}

export async function getNodeDetail(node_id: string, now_ms?: number): Promise<NodeDetail> {
  const params = typeof now_ms === 'number' ? { node_id, now_ms } : { node_id }
  const { response } = await rpcCall<typeof params, NodeDetail>('node.get_detail', params)
  return response.result
}

export async function instantiateExercise(
  template_id: string,
  seed?: number,
): Promise<InstantiatedExercise> {
  const params = typeof seed === 'number' ? { template_id, seed } : { template_id }
  const { response } = await rpcCall<typeof params, InstantiatedExercise>(
    'exercise.instantiate',
    params,
  )
  return response.result
}

export async function submitExercise(params: {
  template_id: string
  seed: number
  response: Record<string, unknown>
  grade?: number
  hints_used?: number
  duration_ms?: number
}): Promise<ExerciseSubmitResult> {
  const { response } = await rpcCall<typeof params, ExerciseSubmitResult>(
    'exercise.submit',
    params,
  )
  return response.result
}

export async function runCppSandbox(params: {
  code: string
  node_id?: string
  template_id?: string
}): Promise<SandboxCompileResult> {
  const { response } = await rpcCall<typeof params, SandboxCompileResult>(
    'sandbox.compile_and_run',
    params,
  )
  return response.result
}
