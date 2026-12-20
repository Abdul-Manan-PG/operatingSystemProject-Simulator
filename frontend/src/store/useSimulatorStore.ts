import { create } from "zustand";
import type {
  BlockFx,
  ConnectionStatus,
  FailedRequestInfo,
  LogEntry,
  PlaybackMode,
  Policy,
  RequestToken,
  Snapshot,
  Stats,
  ThreadStatus,
  VBlock,
  ViewId,
  VisualState,
} from "../types/simulator";

const MAX_LOG_ENTRIES = 200;

const emptyStats = (total = 1000): Stats => ({
  used: 0,
  free: total,
  freeBlocks: 1,
  largestFree: total,
  extFrag: 0,
  allocOk: 0,
  allocFail: 0,
  compactions: 0,
});

const initialVisualState = (): VisualState => ({
  total: 1000,
  policy: "FIRST_FIT",
  blocks: [{ id: 1, start: 0, size: 1000, state: "FREE", pid: 0 }],
  queue: { cap: 5, items: [], depth: 0, empty: 5, full: 0 },
  threads: {},
  mutexHolder: null,
  stats: emptyStats(1000),
  processes: [],
  unsafe: false,
  autoCompact: false,
  banner: null,
  seq: 0,
});

interface SimulatorStore {
  visual: VisualState;
  mode: PlaybackMode;
  speedMs: number;
  reduceMotion: boolean;
  isPlaying: boolean;
  activeView: ViewId;
  connectionStatus: ConnectionStatus;
  eventLog: LogEntry[];
  caption: string;
  requestToken: RequestToken | null;
  mergeLabel: string | null;
  moveLabel: string | null;
  failedRequest: FailedRequestInfo | null;

  setActiveView: (view: ViewId) => void;
  setMode: (mode: PlaybackMode) => void;
  setSpeedMs: (ms: number) => void;
  setReduceMotion: (value: boolean) => void;
  setIsPlaying: (value: boolean) => void;
  setConnectionStatus: (status: ConnectionStatus) => void;
  setCaption: (text: string) => void;
  setRequestToken: (token: RequestToken | null) => void;
  setMergeLabel: (label: string | null) => void;
  setMoveLabel: (label: string | null) => void;
  setFailedRequest: (info: FailedRequestInfo | null) => void;
  setAutoCompact: (enabled: boolean) => void;

  loadInitialState: (
    total: number,
    blocks: VBlock[],
    policy?: Policy,
    queueCap?: number,
  ) => void;
  applySnapshot: (snap: Snapshot) => void;
  setPolicy: (policy: Policy) => void;
  setBlockFx: (blockId: number, fx: BlockFx) => void;
  clearBlockFx: (blockId?: number) => void;
  splitBlock: (
    blockId: number,
    usedId: number,
    remainderId: number,
    pid: number,
    usedSize: number,
    remSize: number,
  ) => void;
  freeBlock: (blockId: number) => void;
  mergeBlocks: (keptId: number, removedIds: number[], newSize: number) => void;
  moveBlock: (blockId: number, to: number) => void;
  compactEnd: (freeStart: number, freeSize: number) => void;
  updateStats: (stats: Partial<Stats>) => void;
  updateQueue: (patch: {
    depth?: number;
    empty?: number;
    full?: number;
    putPid?: number;
    getPid?: number;
  }) => void;
  setThreadState: (thread: string, status: ThreadStatus) => void;
  setMutexHolder: (holder: string | null) => void;
  setBanner: (banner: string | null) => void;
  setSeq: (seq: number) => void;
  appendLog: (entry: LogEntry) => void;
  resetLog: () => void;
}

export const useSimulatorStore = create<SimulatorStore>((set) => ({
  visual: initialVisualState(),
  mode: "play",
  speedMs: 550,
  reduceMotion: false,
  isPlaying: false,
  activeView: "L1",
  connectionStatus: "mock",
  eventLog: [],
  caption: "Press Play or Step to begin playback.",
  requestToken: null,
  mergeLabel: null,
  moveLabel: null,
  failedRequest: null,

  setActiveView: (activeView) => set({ activeView }),
  setMode: (mode) => set({ mode }),
  setSpeedMs: (speedMs) => set({ speedMs }),
  setReduceMotion: (reduceMotion) => set({ reduceMotion }),
  setIsPlaying: (isPlaying) => set({ isPlaying }),
  setConnectionStatus: (connectionStatus) => set({ connectionStatus }),
  setCaption: (caption) => set({ caption }),
  setRequestToken: (requestToken) => set({ requestToken }),
  setMergeLabel: (mergeLabel) => set({ mergeLabel }),
  setMoveLabel: (moveLabel) => set({ moveLabel }),
  setFailedRequest: (failedRequest) => set({ failedRequest }),
  setAutoCompact: (autoCompact) =>
    set((state) => ({ visual: { ...state.visual, autoCompact } })),

  loadInitialState: (total, blocks, policy = "FIRST_FIT", queueCap = 5) =>
    set(() => {
      const clonedBlocks = blocks.map((b) => ({ ...b, fx: undefined }));
      const used = clonedBlocks
        .filter((b) => b.state === "USED")
        .reduce((sum, b) => sum + b.size, 0);
      const freeList = clonedBlocks.filter((b) => b.state === "FREE");
      const free = freeList.reduce((sum, b) => sum + b.size, 0);
      const largestFree = freeList.reduce(
        (max, b) => (b.size > max ? b.size : max),
        0,
      );
      const extFrag = free === 0 ? 0 : 1 - largestFree / free;

      return {
        visual: {
          total,
          policy,
          blocks: clonedBlocks,
          queue: { cap: queueCap, items: [], depth: 0, empty: queueCap, full: 0 },
          threads: {},
          mutexHolder: null,
          stats: {
            used,
            free,
            freeBlocks: freeList.length,
            largestFree,
            extFrag,
            allocOk: 0,
            allocFail: 0,
            compactions: 0,
          },
          processes: [],
          unsafe: false,
          autoCompact: false,
          banner: null,
          seq: 0,
        },
        eventLog: [],
        requestToken: null,
        mergeLabel: null,
        moveLabel: null,
        failedRequest: null,
        caption: "Ready. Press Play or Step to run this lesson.",
      };
    }),

  applySnapshot: (snap) =>
    set((state) => ({
      visual: {
        ...state.visual,
        total: snap.total,
        policy: snap.policy,
        blocks: snap.blocks.map((b) => ({ ...b })),
        stats: { ...snap.stats },
        queue: {
          cap: snap.queue.capacity,
          items: state.visual.queue.items,
          depth: snap.queue.depth,
          empty: snap.queue.empty,
          full: snap.queue.full,
        },
        processes: snap.processes.map((p) => ({ ...p })),
        unsafe: snap.unsafe,
        autoCompact: snap.autoCompact ?? state.visual.autoCompact,
        seq: snap.seq,
      },
      mode: snap.mode,
    })),

  setPolicy: (policy) =>
    set((state) => ({ visual: { ...state.visual, policy } })),

  setBlockFx: (blockId, fx) =>
    set((state) => ({
      visual: {
        ...state.visual,
        blocks: state.visual.blocks.map((b) =>
          b.id === blockId ? { ...b, fx } : b,
        ),
      },
    })),

  clearBlockFx: (blockId) =>
    set((state) => ({
      visual: {
        ...state.visual,
        blocks: state.visual.blocks.map((b) =>
          blockId === undefined || b.id === blockId ? { ...b, fx: undefined } : b,
        ),
      },
    })),

  splitBlock: (blockId, usedId, remainderId, pid, usedSize, remSize) =>
    set((state) => {
      const idx = state.visual.blocks.findIndex((b) => b.id === blockId);
      if (idx === -1) return state;

      const target = state.visual.blocks[idx];
      const usedBlock: VBlock = {
        id: usedId,
        start: target.start,
        size: usedSize,
        state: "USED",
        pid,
        fx: "chosen",
      };
      const replacement: VBlock[] =
        remSize > 0
          ? [
              usedBlock,
              {
                id: remainderId,
                start: target.start + usedSize,
                size: remSize,
                state: "FREE",
                pid: 0,
              },
            ]
          : [usedBlock];

      const nextBlocks = [
        ...state.visual.blocks.slice(0, idx),
        ...replacement,
        ...state.visual.blocks.slice(idx + 1),
      ];

      return { visual: { ...state.visual, blocks: nextBlocks } };
    }),

  freeBlock: (blockId) =>
    set((state) => ({
      visual: {
        ...state.visual,
        blocks: state.visual.blocks.map((b) =>
          b.id === blockId ? { ...b, state: "FREE", pid: 0, fx: undefined } : b,
        ),
      },
    })),

  mergeBlocks: (keptId, removedIds, newSize) =>
    set((state) => {
      const removed = new Set(removedIds);
      const nextBlocks = state.visual.blocks
        .filter((b) => !removed.has(b.id))
        .map((b) =>
          b.id === keptId
            ? { ...b, size: newSize, state: "FREE" as const, pid: 0, fx: undefined }
            : b,
        );
      return { visual: { ...state.visual, blocks: nextBlocks } };
    }),

  moveBlock: (blockId, to) =>
    set((state) => ({
      visual: {
        ...state.visual,
        blocks: state.visual.blocks.map((b) =>
          b.id === blockId ? { ...b, start: to, fx: "moving" } : b,
        ),
      },
    })),

  compactEnd: (freeStart, freeSize) =>
    set((state) => {
      const usedBlocks = state.visual.blocks
        .filter((b) => b.state === "USED")
        .sort((a, b) => a.start - b.start)
        .map((b) => ({ ...b, fx: undefined }));
      const nextId =
        state.visual.blocks.reduce((max, b) => (b.id > max ? b.id : max), 0) + 1;
      const mergedFree: VBlock[] =
        freeSize > 0
          ? [
              {
                id: nextId,
                start: freeStart,
                size: freeSize,
                state: "FREE",
                pid: 0,
              },
            ]
          : [];
      return {
        visual: {
          ...state.visual,
          blocks: [...usedBlocks, ...mergedFree],
          banner: null,
        },
      };
    }),

  updateStats: (stats) =>
    set((state) => ({
      visual: { ...state.visual, stats: { ...state.visual.stats, ...stats } },
    })),

  updateQueue: (patch) =>
    set((state) => {
      let items = state.visual.queue.items;
      if (patch.putPid !== undefined) {
        items = [...items, patch.putPid];
      }
      if (patch.getPid !== undefined) {
        const idx = items.indexOf(patch.getPid);
        items =
          idx >= 0 ? [...items.slice(0, idx), ...items.slice(idx + 1)] : items.slice(1);
      }
      return {
        visual: {
          ...state.visual,
          queue: {
            ...state.visual.queue,
            items,
            depth: patch.depth ?? state.visual.queue.depth,
            empty: patch.empty ?? state.visual.queue.empty,
            full: patch.full ?? state.visual.queue.full,
          },
        },
      };
    }),

  setThreadState: (thread, status) =>
    set((state) => ({
      visual: {
        ...state.visual,
        threads: { ...state.visual.threads, [thread]: status },
      },
    })),

  setMutexHolder: (mutexHolder) =>
    set((state) => ({ visual: { ...state.visual, mutexHolder } })),

  setBanner: (banner) =>
    set((state) => ({ visual: { ...state.visual, banner } })),

  setSeq: (seq) =>
    set((state) => ({ visual: { ...state.visual, seq } })),

  appendLog: (entry) =>
    set((state) => {
      const next = [...state.eventLog, entry];
      return {
        eventLog:
          next.length > MAX_LOG_ENTRIES
            ? next.slice(next.length - MAX_LOG_ENTRIES)
            : next,
      };
    }),

  resetLog: () => set({ eventLog: [] }),
}));
