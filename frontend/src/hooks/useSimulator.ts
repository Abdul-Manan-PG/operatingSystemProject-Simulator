import { useCallback, useEffect, useRef } from "react";
import { MOCK_LESSONS } from "../data/lessons";
import { playEvent } from "../engine/EventPlayer";
import { useSimulatorStore } from "../store/useSimulatorStore";
import type {
  AllocateResult,
  CompactResult,
  CompareResponse,
  LessonId,
  PlaybackMode,
  Policy,
  RaceDemoResult,
  SimEvent,
  Snapshot,
  TerminateResult,
  ViewId,
} from "../types/simulator";

const USE_MOCK = import.meta.env.VITE_USE_MOCK === "true";

const isLessonId = (view: ViewId): view is LessonId =>
  view === "L1" ||
  view === "L2" ||
  view === "L3" ||
  view === "L4" ||
  view === "L5" ||
  view === "L6" ||
  view === "L7" ||
  view === "L8";

export interface LivePolicyRun {
  policy: Policy;
  initial: Snapshot;
  events: SimEvent[];
  result: AllocateResult;
  finalSnapshot: Snapshot;
}

export interface LiveRaceRun {
  events: SimEvent[];
  result: RaceDemoResult;
  finalSnapshot: Snapshot;
}

export function useSimulator() {
  const activeView = useSimulatorStore((s) => s.activeView);
  const mode = useSimulatorStore((s) => s.mode);
  const isPlaying = useSimulatorStore((s) => s.isPlaying);

  const mockIndexRef = useRef(0);
  const runningRef = useRef(false);
  const generationRef = useRef(0);
  const wsRef = useRef<WebSocket | null>(null);
  const wsQueueRef = useRef<SimEvent[]>([]);
  const wsDrainingRef = useRef(false);
  const captureSinkRef = useRef<SimEvent[] | null>(null);

  const sleepWithMode = useCallback(async (units = 1): Promise<void> => {
    const state = useSimulatorStore.getState();
    if (state.mode === "fast" || state.reduceMotion) {
      return;
    }
    const ms = Math.max(40, Math.round(state.speedMs * units));
    await new Promise<void>((resolve) => {
      window.setTimeout(resolve, ms);
    });
  }, []);

  const drainWsQueue = useCallback(async () => {
    if (wsDrainingRef.current) return;
    wsDrainingRef.current = true;
    try {
      while (wsQueueRef.current.length > 0) {
        const next = wsQueueRef.current.shift();
        if (!next) continue;
        await playEvent(next, {
          wait: sleepWithMode,
          store: () => useSimulatorStore.getState(),
        });
      }
    } finally {
      wsDrainingRef.current = false;
    }
  }, [sleepWithMode]);

  const resetLesson = useCallback(async (view: ViewId) => {
    generationRef.current += 1;
    runningRef.current = false;
    mockIndexRef.current = 0;
    wsQueueRef.current = [];

    const store = useSimulatorStore.getState();
    store.setIsPlaying(false);
    store.setRequestToken(null);
    store.setMergeLabel(null);
    store.setMoveLabel(null);
    store.setFailedRequest(null);
    store.setBanner(null);

    if (USE_MOCK && isLessonId(view)) {
      const mock = MOCK_LESSONS[view];
      store.loadInitialState(
        mock.initial.total,
        mock.initial.blocks,
        mock.initial.policy ?? "FIRST_FIT",
        mock.initial.queueCap ?? 5,
      );
      store.setConnectionStatus("mock");
      return;
    }

    if (
      !USE_MOCK &&
      (view === "L1" ||
        view === "L2" ||
        view === "L3" ||
        view === "L4" ||
        view === "L5" ||
        view === "L6" ||
        view === "L7" ||
        view === "L8")
    ) {
      try {
        const res = await fetch(`/api/scenario/${view}`, { method: "POST" });
        if (res.ok) {
          const snap = (await res.json()) as Snapshot;
          useSimulatorStore.getState().applySnapshot(snap);
          useSimulatorStore.getState().resetLog();
          useSimulatorStore
            .getState()
            .setCaption(`Loaded scenario ${view} from live backend.`);
        }
      } catch {
        useSimulatorStore.getState().setConnectionStatus("reconnecting");
      }
    }
  }, []);

  const stepOnce = useCallback(async () => {
    const store = useSimulatorStore.getState();
    if (USE_MOCK) {
      if (!isLessonId(store.activeView)) return;
      const mock = MOCK_LESSONS[store.activeView];
      if (mockIndexRef.current >= mock.events.length) {
        store.setCaption("Lesson complete. Press Reset to replay.");
        store.setIsPlaying(false);
        return;
      }
      const ev = mock.events[mockIndexRef.current];
      mockIndexRef.current += 1;
      await playEvent(ev, {
        wait: sleepWithMode,
        store: () => useSimulatorStore.getState(),
      });
      if (mockIndexRef.current >= mock.events.length) {
        useSimulatorStore.getState().setIsPlaying(false);
      }
      return;
    }

    await fetch("/api/step", { method: "POST" }).catch(() => undefined);
  }, [sleepWithMode]);

  const playMockLoop = useCallback(async () => {
    if (runningRef.current) return;
    runningRef.current = true;
    const myGen = generationRef.current;

    while (
      generationRef.current === myGen &&
      useSimulatorStore.getState().isPlaying
    ) {
      const view = useSimulatorStore.getState().activeView;
      if (!isLessonId(view)) break;

      const mock = MOCK_LESSONS[view];
      if (mockIndexRef.current >= mock.events.length) {
        useSimulatorStore.getState().setIsPlaying(false);
        useSimulatorStore
          .getState()
          .setCaption("Lesson complete. Press Reset to replay.");
        break;
      }

      const ev = mock.events[mockIndexRef.current];
      mockIndexRef.current += 1;
      await playEvent(ev, {
        wait: sleepWithMode,
        store: () => useSimulatorStore.getState(),
      });
    }

    if (generationRef.current === myGen) {
      runningRef.current = false;
    }
  }, [sleepWithMode]);

  const refreshSnapshot = useCallback(async () => {
    if (USE_MOCK) return;
    try {
      const res = await fetch("/api/snapshot");
      if (!res.ok) return;
      const snap = (await res.json()) as Snapshot;
      useSimulatorStore.getState().applySnapshot(snap);
    } catch {
      useSimulatorStore.getState().setConnectionStatus("reconnecting");
    }
  }, []);

  const initPool = useCallback(
    async (size: number, policy: Policy): Promise<boolean> => {
      if (USE_MOCK) return false;
      wsQueueRef.current = [];
      const store = useSimulatorStore.getState();
      store.setIsPlaying(false);
      store.setRequestToken(null);
      store.setMergeLabel(null);
      store.setFailedRequest(null);
      store.setBanner(null);

      try {
        const res = await fetch("/api/init", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ size, policy }),
        });
        if (!res.ok) return false;
        const snap = (await res.json()) as Snapshot;
        useSimulatorStore.getState().applySnapshot(snap);
        useSimulatorStore.getState().resetLog();
        useSimulatorStore
          .getState()
          .setCaption(`Initialized ${size} KB pool (${policy}).`);
        return true;
      } catch {
        useSimulatorStore.getState().setConnectionStatus("reconnecting");
        return false;
      }
    },
    [],
  );

  const allocateProcess = useCallback(
    async (
      pid: number,
      size: number,
      holdMs = 0,
    ): Promise<AllocateResult> => {
      if (USE_MOCK) {
        return {
          ok: false,
          error:
            "Interactive allocation runs against the live C backend. Use Play/Step in Mock Mode.",
        };
      }

      try {
        const res = await fetch("/api/process", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ pid, size, holdMs }),
        });
        const body = (await res.json()) as {
          queued?: boolean;
          holdMs?: number;
          allocated?: boolean;
          pid?: number;
          size?: number;
          start?: number;
          reason?: string;
          error?: string;
        };
        if (!res.ok) {
          return {
            ok: false,
            reason: body.reason,
            error: body.error ?? `Request failed (${res.status})`,
          };
        }
        return {
          ok: true,
          queued: body.queued,
          holdMs: body.holdMs,
          allocated: body.allocated,
          pid: body.pid,
          size: body.size,
          start: body.start,
          reason: body.reason,
        };
      } catch {
        return { ok: false, error: "Could not reach backend server." };
      }
    },
    [],
  );

  const terminateProcess = useCallback(
    async (pid: number): Promise<TerminateResult> => {
      if (USE_MOCK) {
        return {
          ok: false,
          error:
            "Interactive termination runs against the live C backend. Use Play/Step in Mock Mode.",
        };
      }

      try {
        const res = await fetch(`/api/process/${encodeURIComponent(String(pid))}`, {
          method: "DELETE",
        });
        const body = (await res.json()) as {
          freed?: boolean;
          pid?: number;
          blocksFreed?: number;
          error?: string;
        };
        if (!res.ok) {
          return {
            ok: false,
            error: body.error ?? `Request failed (${res.status})`,
          };
        }
        await refreshSnapshot();
        return {
          ok: true,
          freed: body.freed,
          pid: body.pid,
          blocksFreed: body.blocksFreed,
        };
      } catch {
        return { ok: false, error: "Could not reach backend server." };
      }
    },
    [refreshSnapshot],
  );

  const runCompact = useCallback(async (): Promise<CompactResult> => {
    if (USE_MOCK) {
      return {
        ok: false,
        error:
          "Live compaction runs against the Linux C backend. Use Play/Step in Mock Mode.",
      };
    }

    try {
      const res = await fetch("/api/compact", { method: "POST" });
      const body = (await res.json()) as {
        compacted?: boolean;
        blocksMoved?: number;
        error?: string;
      };
      if (!res.ok) {
        return {
          ok: false,
          error: body.error ?? `Compaction failed (${res.status})`,
        };
      }
      await refreshSnapshot();
      return {
        ok: true,
        compacted: body.compacted,
        blocksMoved: body.blocksMoved,
      };
    } catch {
      return { ok: false, error: "Could not reach backend server." };
    }
  }, [refreshSnapshot]);

  const setAutoCompact = useCallback(
    async (enabled: boolean): Promise<boolean> => {
      useSimulatorStore.getState().setAutoCompact(enabled);
      if (USE_MOCK) return true;
      try {
        const res = await fetch("/api/compact", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ autoCompact: enabled }),
        });
        return res.ok;
      } catch {
        return false;
      }
    },
    [],
  );

  const setUnsafeMode = useCallback(async (enabled: boolean): Promise<boolean> => {
    if (USE_MOCK) return true;
    try {
      const res = await fetch("/api/unsafe", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ enabled }),
      });
      if (res.ok) {
        await refreshSnapshot();
      }
      return res.ok;
    } catch {
      return false;
    }
  }, [refreshSnapshot]);

  const runL7LiveDemo = useCallback(
    async (
      mode: "unsafe" | "safe",
      threads = 2,
      size = 200,
    ): Promise<LiveRaceRun | null> => {
      if (USE_MOCK) return null;

      const captured: SimEvent[] = [];
      captureSinkRef.current = captured;

      try {
        const res = await fetch("/api/unsafe", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({
            enabled: mode === "unsafe",
            runDemo: true,
            threads,
            size,
          }),
        });
        const body = (await res.json()) as {
          unsafe?: boolean;
          racesDetected?: number;
          consistent?: boolean;
          error?: string;
        };

        await new Promise<void>((resolve) => {
          window.setTimeout(resolve, 160);
        });
        captureSinkRef.current = null;

        const snapRes = await fetch("/api/snapshot");
        if (!snapRes.ok) return null;
        const finalSnapshot = (await snapRes.json()) as Snapshot;

        return {
          events: captured,
          result: {
            ok: res.ok,
            unsafe: body.unsafe,
            racesDetected: body.racesDetected,
            consistent: body.consistent,
            error: body.error,
          },
          finalSnapshot,
        };
      } catch {
        captureSinkRef.current = null;
        return null;
      }
    },
    [],
  );

  const loadScenario = useCallback(async (scenarioId: string): Promise<boolean> => {
    if (USE_MOCK) return false;
    wsQueueRef.current = [];
    const store = useSimulatorStore.getState();
    store.setIsPlaying(false);
    store.setRequestToken(null);
    store.setMergeLabel(null);
    store.setMoveLabel(null);
    store.setFailedRequest(null);
    store.setBanner(null);

    try {
      const res = await fetch(`/api/scenario/${encodeURIComponent(scenarioId)}`, {
        method: "POST",
      });
      if (!res.ok) return false;
      const snap = (await res.json()) as Snapshot;
      useSimulatorStore.getState().applySnapshot(snap);
      useSimulatorStore.getState().resetLog();
      useSimulatorStore
        .getState()
        .setCaption(`Loaded preset ${scenarioId} from live backend.`);
      return true;
    } catch {
      useSimulatorStore.getState().setConnectionStatus("reconnecting");
      return false;
    }
  }, []);

  const runL2LiveComparison = useCallback(
    async (pid: number, size: number): Promise<LivePolicyRun[] | null> => {
      if (USE_MOCK) return null;

      const policies: Policy[] = ["FIRST_FIT", "BEST_FIT", "WORST_FIT"];
      const runs: LivePolicyRun[] = [];
      const prevMode = useSimulatorStore.getState().mode;

      await fetch("/api/mode", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ mode: "fast" }),
      }).catch(() => undefined);

      try {
        for (const policy of policies) {
          const scRes = await fetch("/api/scenario/L2", { method: "POST" });
          if (!scRes.ok) return null;
          const initial = (await scRes.json()) as Snapshot;

          const polRes = await fetch("/api/policy", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ policy }),
          });
          if (!polRes.ok) return null;

          const captured: SimEvent[] = [];
          captureSinkRef.current = captured;

          const procRes = await fetch("/api/process", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ pid, size }),
          });
          const body = (await procRes.json()) as {
            queued?: boolean;
            allocated?: boolean;
            pid?: number;
            size?: number;
            start?: number;
            reason?: string;
            error?: string;
          };

          // Allow allocator consumer thread + Mongoose poll loop to flush WS frames.
          await new Promise<void>((resolve) => {
            window.setTimeout(resolve, 180);
          });
          captureSinkRef.current = null;

          const snapRes = await fetch("/api/snapshot");
          if (!snapRes.ok) return null;
          const finalSnapshot = (await snapRes.json()) as Snapshot;

          runs.push({
            policy,
            initial,
            events: captured,
            result: {
              ok: procRes.ok,
              queued: body.queued,
              allocated: body.allocated,
              pid: body.pid,
              size: body.size,
              start: body.start,
              reason: body.reason,
              error: body.error,
            },
            finalSnapshot,
          });
        }
      } finally {
        captureSinkRef.current = null;
        await fetch("/api/mode", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ mode: prevMode }),
        }).catch(() => undefined);
      }

      return runs;
    },
    [],
  );

  // Load initial state on view change
  useEffect(() => {
    void resetLesson(activeView);
  }, [activeView, resetLesson]);

  // Drive mock playback loop when playing
  useEffect(() => {
    if (USE_MOCK && isPlaying && mode !== "step") {
      void playMockLoop();
    }
  }, [isPlaying, mode, playMockLoop]);

  // Live mode: WebSocket + periodic /api/snapshot resync
  useEffect(() => {
    if (USE_MOCK) {
      useSimulatorStore.getState().setConnectionStatus("mock");
      return;
    }

    let cancelled = false;
    let reconnectTimer: number | undefined;

    const fetchSnapshot = async () => {
      if (captureSinkRef.current !== null || wsDrainingRef.current) return;
      try {
        const res = await fetch("/api/snapshot");
        if (!res.ok) return;
        const snap = (await res.json()) as Snapshot;
        if (!cancelled && captureSinkRef.current === null && !wsDrainingRef.current) {
          useSimulatorStore.getState().applySnapshot(snap);
        }
      } catch {
        if (!cancelled) {
          useSimulatorStore.getState().setConnectionStatus("reconnecting");
        }
      }
    };

    const connectWs = () => {
      if (cancelled) return;
      const proto = window.location.protocol === "https:" ? "wss:" : "ws:";
      const ws = new WebSocket(`${proto}//${window.location.host}/ws`);
      wsRef.current = ws;

      ws.onopen = () => {
        if (cancelled) return;
        useSimulatorStore.getState().setConnectionStatus("connected");
        void fetchSnapshot();
      };

      ws.onmessage = (msg) => {
        try {
          const ev = JSON.parse(String(msg.data)) as SimEvent;
          if (captureSinkRef.current !== null) {
            captureSinkRef.current.push(ev);
            return;
          }
          wsQueueRef.current.push(ev);
          void drainWsQueue();
        } catch {
          // Ignore malformed frame and rely on snapshot resync
        }
      };

      ws.onclose = () => {
        if (cancelled) return;
        useSimulatorStore.getState().setConnectionStatus("reconnecting");
        reconnectTimer = window.setTimeout(connectWs, 1500);
      };

      ws.onerror = () => {
        ws.close();
      };
    };

    connectWs();
    const resyncId = window.setInterval(() => void fetchSnapshot(), 2000);

    return () => {
      cancelled = true;
      window.clearInterval(resyncId);
      if (reconnectTimer !== undefined) {
        window.clearTimeout(reconnectTimer);
      }
      wsRef.current?.close();
    };
  }, [drainWsQueue]);

  const changePolicy = useCallback(async (policy: Policy) => {
    useSimulatorStore.getState().setPolicy(policy);
    if (!USE_MOCK) {
      await fetch("/api/policy", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ policy }),
      }).catch(() => undefined);
    }
  }, []);

  const changeMode = useCallback(async (nextMode: PlaybackMode) => {
    useSimulatorStore.getState().setMode(nextMode);
    if (!USE_MOCK) {
      await fetch("/api/mode", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ mode: nextMode }),
      }).catch(() => undefined);
    }
  }, []);

  const changeSpeed = useCallback(async (ms: number) => {
    useSimulatorStore.getState().setSpeedMs(ms);
    if (!USE_MOCK) {
      await fetch("/api/speed", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ ms }),
      }).catch(() => undefined);
    }
  }, []);

  const runCompare = useCallback(
    async (
      seed: number,
      n: number,
      poolSize = 1000,
      autoCompact = false,
    ): Promise<CompareResponse | null> => {
      if (USE_MOCK) {
        const s = Math.max(0, Math.floor(seed));
        const reqs = Math.max(1, Math.min(500, Math.floor(n)));
        const baseFail = Math.max(1, Math.round(reqs * (0.06 + (s % 7) * 0.01)));
        const ffFail = autoCompact ? Math.max(0, Math.floor(baseFail / 3)) : baseFail + 1;
        const bfFail = autoCompact ? Math.max(0, Math.floor(baseFail / 4)) : baseFail;
        const wfFail = autoCompact ? Math.max(0, Math.floor(baseFail / 3)) : baseFail + 2;
        const comps = autoCompact ? Math.max(1, Math.floor(baseFail / 2)) : 0;
        const mockResp: CompareResponse = {
          seed: s,
          n: reqs,
          poolSize,
          autoCompact,
          results: [
            {
              policy: "FIRST_FIT",
              allocOk: reqs - ffFail,
              failures: ffFail,
              peakExtFrag: autoCompact ? 0.18 : 0.44,
              compactions: comps,
              avgAllocTimeUs: 1.12,
              finalUsed: Math.round(poolSize * 0.72),
              finalFree: Math.round(poolSize * 0.28),
            },
            {
              policy: "BEST_FIT",
              allocOk: reqs - bfFail,
              failures: bfFail,
              peakExtFrag: autoCompact ? 0.15 : 0.37,
              compactions: comps,
              avgAllocTimeUs: 1.68,
              finalUsed: Math.round(poolSize * 0.78),
              finalFree: Math.round(poolSize * 0.22),
            },
            {
              policy: "WORST_FIT",
              allocOk: reqs - wfFail,
              failures: wfFail,
              peakExtFrag: autoCompact ? 0.2 : 0.51,
              compactions: comps,
              avgAllocTimeUs: 1.54,
              finalUsed: Math.round(poolSize * 0.66),
              finalFree: Math.round(poolSize * 0.34),
            },
          ],
        };
        useSimulatorStore
          .getState()
          .setCaption(
            `Mock preview: compared 3 policies on seed=${s}, n=${reqs}. Run with Ubuntu backend for live measured C timings.`,
          );
        return mockResp;
      }

      try {
        const res = await fetch("/api/compare", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ seed, n, poolSize, autoCompact }),
        });
        if (!res.ok) {
          useSimulatorStore
            .getState()
            .setCaption(`Policy comparison failed (HTTP ${res.status}).`);
          return null;
        }
        const data = (await res.json()) as CompareResponse;
        useSimulatorStore
          .getState()
          .setCaption(
            `Compared FIRST_FIT, BEST_FIT, and WORST_FIT on seed=${data.seed}, n=${data.n} (${data.poolSize} KB pool).`,
          );
        return data;
      } catch {
        useSimulatorStore
          .getState()
          .setCaption("Network error while running policy comparison.");
        return null;
      }
    },
    [],
  );

  return {
    useMock: USE_MOCK,
    stepOnce,
    resetLesson,
    changePolicy,
    changeMode,
    changeSpeed,
    allocateProcess,
    terminateProcess,
    runCompact,
    setAutoCompact,
    setUnsafeMode,
    runL7LiveDemo,
    loadScenario,
    initPool,
    refreshSnapshot,
    runL2LiveComparison,
    runCompare,
    sleepWithMode,
  };
}
