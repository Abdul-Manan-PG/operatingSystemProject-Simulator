import { useSimulatorStore } from "../store/useSimulatorStore";
import type { EventType, SimEvent } from "../types/simulator";

export interface AnimationContext {
  wait: (units?: number) => Promise<void>;
  store: () => ReturnType<typeof useSimulatorStore.getState>;
}

type EventHandler = (e: SimEvent, ctx: AnimationContext) => Promise<void>;

const asNumber = (v: unknown, fallback = 0): number =>
  typeof v === "number" && Number.isFinite(v) ? v : fallback;

const asString = (v: unknown, fallback = ""): string =>
  typeof v === "string" ? v : fallback;

const asBoolean = (v: unknown, fallback = false): boolean =>
  typeof v === "boolean" ? v : fallback;

const asNumberArray = (v: unknown): number[] =>
  Array.isArray(v) ? v.filter((x): x is number => typeof x === "number") : [];

const summarizeEvent = (e: SimEvent): string => {
  switch (e.type) {
    case "REQUEST_CREATED":
      return `P${e.pid} requested ${asNumber(e.data.size)} KB`;
    case "QUEUE_PUT":
      return `Enqueued P${e.pid} (depth=${asNumber(e.data.depth)}, empty=${asNumber(e.data.empty)}, full=${asNumber(e.data.full)})`;
    case "QUEUE_GET":
      return `Dequeued P${e.pid} (depth=${asNumber(e.data.depth)}, empty=${asNumber(e.data.empty)}, full=${asNumber(e.data.full)})`;
    case "SEM_WAIT_BLOCKED":
      return `${asString(e.data.thread, "thread")} blocked on '${asString(e.data.sem)}'`;
    case "SEM_POST":
      return `sem_post('${asString(e.data.sem)}') -> ${asNumber(e.data.value)}`;
    case "MUTEX_LOCK":
      return `${asString(e.data.thread)} acquired pool mutex`;
    case "MUTEX_WAIT":
      return `${asString(e.data.thread)} waiting for mutex (held by ${asString(e.data.holder)})`;
    case "MUTEX_UNLOCK":
      return `${asString(e.data.thread)} released pool mutex`;
    case "FIT_SCAN":
      return `Scan block #${asNumber(e.data.blockId)} (${asNumber(e.data.size)} KB): ${asBoolean(e.data.fits) ? "fits" : "too small"}`;
    case "FIT_CHOSEN":
      return `Selected block #${asNumber(e.data.blockId)} (${asString(e.data.policy)})`;
    case "BLOCK_SPLIT":
      return `Split #${asNumber(e.data.blockId)} -> P${asNumber(e.data.pid)} (${asNumber(e.data.usedSize)} KB) + free (${asNumber(e.data.remSize)} KB)`;
    case "ALLOC_FAILED":
      return `P${e.pid} (${asNumber(e.data.size)} KB) failed: ${asString(e.data.reason)} (free=${asNumber(e.data.totalFree)}, largest=${asNumber(e.data.largest)})`;
    case "BLOCK_FREED":
      return `Freed block #${asNumber(e.data.blockId)} (P${asNumber(e.data.pid)})`;
    case "BLOCK_MERGED":
      return `Coalesced (${asString(e.data.side)}) -> #${asNumber(e.data.keptId)} (${asNumber(e.data.newSize)} KB)`;
    case "COMPACT_START":
      return `Compaction started (${asNumber(e.data.blocksToMove)} blocks to move)`;
    case "BLOCK_MOVED":
      return `Moved #${asNumber(e.data.blockId)}: ${asNumber(e.data.from)} -> ${asNumber(e.data.to)}`;
    case "COMPACT_END":
      return `Compaction complete: free ${asNumber(e.data.freeSize)} KB at ${asNumber(e.data.freeStart)}`;
    case "RACE_DETECTED":
      return `RACE DETECTED: ${asString(e.data.kind)} on blocks [${asNumberArray(e.data.blockIds).join(", ")}]`;
    case "STATS_UPDATED":
      return `Stats updated (used=${asNumber(e.data.used)}, free=${asNumber(e.data.free)})`;
  }
};

const handlers: Record<EventType, EventHandler> = {
  REQUEST_CREATED: async (e, ctx) => {
    const size = asNumber(e.data.size);
    ctx.store().setRequestToken({ pid: e.pid, size });
    ctx.store().setMergeLabel(null);
    ctx.store().setMoveLabel(null);
    ctx.store().setFailedRequest(null);
    ctx.store().setBanner(null);
    ctx.store().setCaption(`Process P${e.pid} requests ${size} KB.`);
    await ctx.wait(1);
  },
  QUEUE_PUT: async (e, ctx) => {
    ctx.store().updateQueue({
      putPid: e.pid,
      depth: asNumber(e.data.depth),
      empty: asNumber(e.data.empty),
      full: asNumber(e.data.full),
    });
    ctx.store().setThreadState(`P${e.pid}`, "running");
    ctx.store().setCaption(`P${e.pid} placed into bounded request queue.`);
    await ctx.wait(0.9);
  },
  QUEUE_GET: async (e, ctx) => {
    ctx.store().updateQueue({
      getPid: e.pid,
      depth: asNumber(e.data.depth),
      empty: asNumber(e.data.empty),
      full: asNumber(e.data.full),
    });
    ctx.store().setThreadState("Allocator", "running");
    ctx.store().setCaption(`Allocator thread dequeued P${e.pid}.`);
    await ctx.wait(0.9);
  },
  SEM_WAIT_BLOCKED: async (e, ctx) => {
    const sem = asString(e.data.sem);
    const thread = asString(e.data.thread, `P${e.pid}`);
    ctx
      .store()
      .setThreadState(thread, sem === "empty" ? "blocked-empty" : "blocked-full");
    ctx.store().setCaption(`${thread} is sleeping on semaphore '${sem}'.`);
    await ctx.wait(1);
  },
  SEM_POST: async (e, ctx) => {
    const thread = asString(e.data.thread, `P${e.pid}`);
    ctx.store().setThreadState(thread, "running");
    ctx.store().setCaption(`Semaphore '${asString(e.data.sem)}' posted; ${thread} woken.`);
    await ctx.wait(1);
  },
  MUTEX_LOCK: async (e, ctx) => {
    const thread = asString(e.data.thread);
    ctx.store().setMutexHolder(thread);
    ctx.store().setThreadState(thread, "running");
    ctx.store().setCaption(`${thread} holds the pool mutex.`);
    await ctx.wait(1);
  },
  MUTEX_WAIT: async (e, ctx) => {
    const thread = asString(e.data.thread);
    ctx.store().setThreadState(thread, "blocked-mutex");
    ctx.store().setCaption(`${thread} is waiting for mutex held by ${asString(e.data.holder)}.`);
    await ctx.wait(1);
  },
  MUTEX_UNLOCK: async (e, ctx) => {
    ctx.store().setMutexHolder(null);
    ctx.store().setCaption(`${asString(e.data.thread)} released the pool mutex.`);
    await ctx.wait(1);
  },
  FIT_SCAN: async (e, ctx) => {
    const blockId = asNumber(e.data.blockId);
    const fits = asBoolean(e.data.fits);
    ctx.store().setBlockFx(blockId, fits ? "scan-ok" : "scan-no");
    ctx
      .store()
      .setCaption(
        `Scanning hole #${blockId} (${asNumber(e.data.size)} KB): ${fits ? "fits" : "too small"}.`,
      );
    await ctx.wait(1);
    ctx.store().clearBlockFx(blockId);
  },
  FIT_CHOSEN: async (e, ctx) => {
    const blockId = asNumber(e.data.blockId);
    ctx.store().setBlockFx(blockId, "chosen");
    ctx
      .store()
      .setCaption(
        `Chosen hole #${blockId} using ${asString(e.data.policy)}.`,
      );
    await ctx.wait(1);
  },
  BLOCK_SPLIT: async (e, ctx) => {
    const blockId = asNumber(e.data.blockId);
    const usedId = asNumber(e.data.usedId);
    const remainderId = asNumber(e.data.remainderId);
    const pid = asNumber(e.data.pid, e.pid);
    const usedSize = asNumber(e.data.usedSize);
    const remSize = asNumber(e.data.remSize);
    ctx.store().splitBlock(blockId, usedId, remainderId, pid, usedSize, remSize);
    ctx.store().setRequestToken(null);
    ctx
      .store()
      .setCaption(
        remSize > 0
          ? `Split hole #${blockId} into P${pid} (${usedSize} KB) and ${remSize} KB remainder.`
          : `Exact fit: hole #${blockId} assigned to P${pid} (${usedSize} KB).`,
      );
    await ctx.wait(1);
    ctx.store().clearBlockFx(usedId);
  },
  ALLOC_FAILED: async (e, ctx) => {
    const reason = asString(e.data.reason);
    const size = asNumber(e.data.size);
    const totalFree = asNumber(e.data.totalFree);
    const largest = asNumber(e.data.largest);
    ctx.store().setFailedRequest({
      pid: e.pid,
      size,
      reason,
      totalFree,
      largest,
    });
    ctx
      .store()
      .setBanner(
        reason === "FRAGMENTED"
          ? `Fragmented, not out of memory: total free ${totalFree} KB >= ${size} KB, but largest hole is ${largest} KB.`
          : `Insufficient memory for ${size} KB.`,
      );
    ctx.store().setRequestToken(null);
    ctx
      .store()
      .setCaption(`Allocation failed for P${e.pid}: ${reason}.`);
    await ctx.wait(1.5);
  },
  BLOCK_FREED: async (e, ctx) => {
    ctx.store().freeBlock(asNumber(e.data.blockId));
    ctx.store().setMergeLabel(null);
    ctx
      .store()
      .setCaption(
        `Block #${asNumber(e.data.blockId)} freed (P${asNumber(e.data.pid)}) — fading to FREE.`,
      );
    await ctx.wait(1);
  },
  BLOCK_MERGED: async (e, ctx) => {
    const keptId = asNumber(e.data.keptId);
    const removedIds = asNumberArray(e.data.removedIds);
    const newSize = asNumber(e.data.newSize);
    const side = asString(e.data.side);

    // Build merge equation label (e.g. "100 + 50 + 70 = 220 KB") before merging.
    const participatingIds = new Set([keptId, ...removedIds]);
    const participating = ctx
      .store()
      .visual.blocks.filter((b) => participatingIds.has(b.id))
      .sort((a, b) => a.start - b.start);
    const equation =
      participating.length >= 2
        ? `${participating.map((b) => b.size).join(" + ")} = ${newSize} KB`
        : `Merged to ${newSize} KB`;

    participating.forEach((b) => ctx.store().setBlockFx(b.id, "merging"));
    ctx.store().setMergeLabel(equation);
    ctx
      .store()
      .setCaption(`Coalescing (${side}): ${equation}`);
    await ctx.wait(0.8);

    ctx.store().mergeBlocks(keptId, removedIds, newSize);
    ctx.store().setBlockFx(keptId, "merging");
    await ctx.wait(1.2);

    ctx.store().clearBlockFx(keptId);
    ctx.store().setMergeLabel(null);
  },
  COMPACT_START: async (e, ctx) => {
    const toMove = asNumber(e.data.blocksToMove);
    ctx.store().setFailedRequest(null);
    ctx.store().setMoveLabel(null);
    ctx.store().setBanner("Compaction: allocation paused");
    ctx
      .store()
      .setCaption(
        toMove > 0
          ? `Compacting pool (${toMove} block(s) to relocate)...`
          : "Pool is already compact (0 blocks to move).",
      );
    await ctx.wait(0.9);
  },
  BLOCK_MOVED: async (e, ctx) => {
    const blockId = asNumber(e.data.blockId);
    const from = asNumber(e.data.from);
    const to = asNumber(e.data.to);
    ctx.store().setMoveLabel(`Relocating P${e.pid}: ${from} → ${to}`);
    ctx.store().moveBlock(blockId, to);
    ctx
      .store()
      .setCaption(`Relocated block #${blockId} (P${e.pid}) from ${from} to ${to}.`);
    await ctx.wait(1);
    ctx.store().clearBlockFx(blockId);
  },
  COMPACT_END: async (e, ctx) => {
    const freeStart = asNumber(e.data.freeStart);
    const freeSize = asNumber(e.data.freeSize);
    ctx.store().compactEnd(freeStart, freeSize);
    ctx.store().setMoveLabel(null);
    ctx
      .store()
      .setCaption(
        freeSize > 0
          ? `Compaction complete: consolidated ${freeSize} KB free block at ${freeStart}.`
          : "Compaction complete: pool is full.",
      );
    await ctx.wait(0.8);
  },
  RACE_DETECTED: async (e, ctx) => {
    const ids = asNumberArray(e.data.blockIds);
    ids.forEach((id) => ctx.store().setBlockFx(id, "race"));
    ctx.store().setBanner(`RACE DETECTED (${asString(e.data.kind)}) — mutex bypassed!`);
    ctx.store().setCaption("Unsafe mode produced a data race / invariant violation.");
    await ctx.wait(1.5);
  },
  STATS_UPDATED: async (e, ctx) => {
    ctx.store().updateStats({
      used: asNumber(e.data.used, ctx.store().visual.stats.used),
      free: asNumber(e.data.free, ctx.store().visual.stats.free),
      freeBlocks: asNumber(e.data.freeBlocks, ctx.store().visual.stats.freeBlocks),
      largestFree: asNumber(e.data.largestFree, ctx.store().visual.stats.largestFree),
      extFrag: asNumber(e.data.extFrag, ctx.store().visual.stats.extFrag),
      allocOk: asNumber(e.data.allocOk, ctx.store().visual.stats.allocOk),
      allocFail: asNumber(e.data.allocFail, ctx.store().visual.stats.allocFail),
      compactions: asNumber(e.data.compactions, ctx.store().visual.stats.compactions),
    });
    await ctx.wait(0.4);
  },
};

export async function playEvent(e: SimEvent, ctx: AnimationContext): Promise<void> {
  const state = ctx.store();
  const isDecorative = e.kind === "decorative" || e.type === "FIT_SCAN";

  if (state.mode === "fast" && isDecorative) {
    return;
  }

  state.setSeq(e.seq);
  state.appendLog({
    seq: e.seq,
    type: e.type,
    pid: e.pid,
    summary: summarizeEvent(e),
  });

  const handler = handlers[e.type];
  if (handler) {
    await handler(e, ctx);
  }
}
