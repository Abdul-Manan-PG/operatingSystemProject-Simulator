export type BlockState = "FREE" | "USED";
export type Policy = "FIRST_FIT" | "BEST_FIT" | "WORST_FIT";
export type PlaybackMode = "play" | "step" | "fast";
export type EventKind = "state" | "decorative";
export type BlockFx =
  | "scan-ok"
  | "scan-no"
  | "chosen"
  | "moving"
  | "merging"
  | "race";
export type ThreadStatus =
  | "running"
  | "blocked-empty"
  | "blocked-full"
  | "blocked-mutex"
  | "idle";

export type ViewId =
  | "L1"
  | "L2"
  | "L3"
  | "L4"
  | "L5"
  | "L6"
  | "L7"
  | "L8"
  | "sandbox"
  | "compare";

export type LessonId = "L1" | "L2" | "L3" | "L4" | "L5" | "L6" | "L7" | "L8";

export type EventType =
  | "REQUEST_CREATED"
  | "QUEUE_PUT"
  | "QUEUE_GET"
  | "SEM_WAIT_BLOCKED"
  | "SEM_POST"
  | "MUTEX_LOCK"
  | "MUTEX_WAIT"
  | "MUTEX_UNLOCK"
  | "FIT_SCAN"
  | "FIT_CHOSEN"
  | "BLOCK_SPLIT"
  | "ALLOC_FAILED"
  | "BLOCK_FREED"
  | "BLOCK_MERGED"
  | "COMPACT_START"
  | "BLOCK_MOVED"
  | "COMPACT_END"
  | "RACE_DETECTED"
  | "STATS_UPDATED";

export interface VBlock {
  id: number;
  start: number;
  size: number;
  state: BlockState;
  pid: number;
  fx?: BlockFx;
}

export interface Stats {
  used: number;
  free: number;
  freeBlocks: number;
  largestFree: number;
  extFrag: number;
  allocOk: number;
  allocFail: number;
  compactions: number;
}

export interface QueueState {
  cap: number;
  items: number[];
  depth: number;
  empty: number;
  full: number;
}

export interface ProcessInfo {
  pid: number;
  size: number;
  state: "waiting" | "running" | "terminated";
  start: number;
}

export interface Snapshot {
  total: number;
  policy: Policy;
  blocks: VBlock[];
  stats: Stats;
  queue: {
    depth: number;
    capacity: number;
    empty: number;
    full: number;
  };
  processes: ProcessInfo[];
  mode: PlaybackMode;
  unsafe: boolean;
  autoCompact?: boolean;
  seq: number;
}

export interface SimEvent {
  seq: number;
  t?: number;
  type: EventType;
  kind?: EventKind;
  pid: number;
  // Validated at runtime in EventPlayer decoder (rules.md R-F1)
  // eslint-disable-next-line @typescript-eslint/no-explicit-any
  data: Record<string, any>;
}

export interface LogEntry {
  seq: number;
  type: EventType;
  pid: number;
  summary: string;
}

export interface VisualState {
  total: number;
  policy: Policy;
  blocks: VBlock[];
  queue: QueueState;
  threads: Record<string, ThreadStatus>;
  mutexHolder: string | null;
  stats: Stats;
  processes: ProcessInfo[];
  unsafe: boolean;
  autoCompact: boolean;
  banner: string | null;
  seq: number;
}

export interface RequestToken {
  pid: number;
  size: number;
}

export interface FailedRequestInfo {
  pid: number;
  size: number;
  reason: string;
  totalFree: number;
  largest: number;
}

export interface AllocateResult {
  ok: boolean;
  queued?: boolean;
  holdMs?: number;
  allocated?: boolean;
  pid?: number;
  size?: number;
  start?: number;
  reason?: string;
  error?: string;
}

export interface TerminateResult {
  ok: boolean;
  freed?: boolean;
  pid?: number;
  blocksFreed?: number;
  error?: string;
}

export interface CompactResult {
  ok: boolean;
  compacted?: boolean;
  blocksMoved?: number;
  error?: string;
}

export interface RaceDemoResult {
  ok: boolean;
  unsafe?: boolean;
  racesDetected?: number;
  consistent?: boolean;
  error?: string;
}

export interface CompareMetrics {
  policy: Policy;
  allocOk: number;
  failures: number;
  peakExtFrag: number;
  compactions: number;
  avgAllocTimeUs: number;
  finalUsed: number;
  finalFree: number;
}

export interface CompareResponse {
  seed: number;
  n: number;
  poolSize: number;
  autoCompact: boolean;
  results: CompareMetrics[];
}

export interface MockLessonFile {
  lesson: LessonId;
  initial: {
    total: number;
    policy?: Policy;
    queueCap?: number;
    blocks: VBlock[];
  };
  events: SimEvent[];
  tracks?: Record<Policy, SimEvent[]>;
  raceTracks?: {
    unsafe: SimEvent[];
    safe: SimEvent[];
  };
}

export type LessonCategory =
  | "Memory Management"
  | "Concurrency & Sync"
  | "Lab & Benchmarks";

export interface LessonMeta {
  id: LessonId;
  category: LessonCategory;
  title: string;
  shortTitle: string;
  subtitle: string;
  objective: string;
  predictPrompt: string;
  takeaway: string;
  scenarios: string;
}

export type ConnectionStatus = "mock" | "connected" | "reconnecting" | "offline";
