import { useCallback, useRef, useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { MutexIcon } from "../components/shared/MutexIcon";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { LESSON_MAP, MOCK_LESSONS } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";
import type { SimEvent, VBlock } from "../types/simulator";

interface LaneView {
  total: number;
  blocks: VBlock[];
  holder: string | null;
  waiters: string[];
  banner: string | null;
  raceDetected: boolean;
  consistent: boolean | null;
}

const makeEmptyLane = (): LaneView => ({
  total: 1000,
  blocks: [{ id: 1, start: 0, size: 1000, state: "FREE", pid: 0 }],
  holder: null,
  waiters: [],
  banner: null,
  raceDetected: false,
  consistent: null,
});

const asNum = (v: unknown, fb = 0): number =>
  typeof v === "number" && Number.isFinite(v) ? v : fb;
const asStr = (v: unknown, fb = ""): string => (typeof v === "string" ? v : fb);

function applyEventToLane(lane: LaneView, ev: SimEvent, isUnsafe: boolean): LaneView {
  const next: LaneView = {
    ...lane,
    blocks: lane.blocks.map((b) => ({ ...b })),
    waiters: [...lane.waiters],
  };

  switch (ev.type) {
    case "MUTEX_LOCK": {
      const t = asStr(ev.data.thread, `P${ev.pid}`);
      next.holder = t;
      next.waiters = next.waiters.filter((w) => w !== t);
      break;
    }
    case "MUTEX_WAIT": {
      const t = asStr(ev.data.thread, `P${ev.pid}`);
      if (!next.waiters.includes(t)) next.waiters.push(t);
      if (!next.holder) next.holder = asStr(ev.data.holder, null as unknown as string);
      break;
    }
    case "MUTEX_UNLOCK": {
      next.holder = null;
      break;
    }
    case "BLOCK_SPLIT": {
      const oldId = asNum(ev.data.blockId);
      const usedId = asNum(ev.data.usedId);
      const remId = asNum(ev.data.remainderId);
      const pid = asNum(ev.data.pid, ev.pid);
      const usedSize = asNum(ev.data.usedSize, 200);
      const remSize = asNum(ev.data.remSize, 0);

      if (isUnsafe) {
        next.blocks.push({
          id: usedId || next.blocks.length + 10,
          start: 0,
          size: usedSize,
          state: "USED",
          pid,
          fx: "race",
        });
      } else {
        const idx = next.blocks.findIndex((b) => b.id === oldId);
        if (idx >= 0) {
          const target = next.blocks[idx];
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
                    id: remId,
                    start: target.start + usedSize,
                    size: remSize,
                    state: "FREE",
                    pid: 0,
                  },
                ]
              : [usedBlock];
          next.blocks = [
            ...next.blocks.slice(0, idx),
            ...replacement,
            ...next.blocks.slice(idx + 1),
          ];
        }
      }
      break;
    }
    case "RACE_DETECTED": {
      const kind = asStr(ev.data.kind, "OVERLAP");
      next.raceDetected = true;
      next.consistent = false;
      next.banner = `RACE_DETECTED (${kind}) — mutex bypassed!`;
      next.blocks = next.blocks.map((b) =>
        b.state === "USED" ? { ...b, fx: "race" } : b,
      );
      break;
    }
    case "STATS_UPDATED": {
      if (!next.raceDetected) {
        const used = asNum(ev.data.used);
        const free = asNum(ev.data.free);
        next.consistent = used + free === next.total;
      }
      break;
    }
    default:
      break;
  }

  return next;
}

export function L7Lesson() {
  const {
    useMock,
    changePolicy,
    changeMode,
    changeSpeed,
    runL7LiveDemo,
    sleepWithMode,
  } = useSimulator();

  const appendLog = useSimulatorStore((s) => s.appendLog);
  const resetLog = useSimulatorStore((s) => s.resetLog);
  const setCaption = useSimulatorStore((s) => s.setCaption);

  const [unsafeLane, setUnsafeLane] = useState<LaneView>(makeEmptyLane);
  const [safeLane, setSafeLane] = useState<LaneView>(makeEmptyLane);
  const [running, setRunning] = useState(false);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const genRef = useRef(0);

  const resetAll = useCallback(() => {
    genRef.current += 1;
    setRunning(false);
    setErrorMsg(null);
    setUnsafeLane(makeEmptyLane());
    setSafeLane(makeEmptyLane());
    resetLog();
    setCaption("L7 ready. Run side-by-side to compare Unsafe (no mutex) vs Safe (mutex).");
  }, [resetLog, setCaption]);

  const playEvents = useCallback(
    async (
      mode: "both" | "unsafe" | "safe",
      unsafeEvents: SimEvent[],
      safeEvents: SimEvent[],
    ) => {
      const myGen = ++genRef.current;
      setRunning(true);
      setErrorMsg(null);
      resetLog();

      if (mode === "both" || mode === "unsafe") setUnsafeLane(makeEmptyLane());
      if (mode === "both" || mode === "safe") setSafeLane(makeEmptyLane());

      const maxLen = Math.max(
        mode === "safe" ? 0 : unsafeEvents.length,
        mode === "unsafe" ? 0 : safeEvents.length,
      );

      let seq = 1;
      for (let i = 0; i < maxLen; i++) {
        if (genRef.current !== myGen) return;

        if (mode !== "safe" && unsafeEvents[i]) {
          const ev = unsafeEvents[i];
          setUnsafeLane((prev) => applyEventToLane(prev, ev, true));
          appendLog({
            seq: seq++,
            type: ev.type,
            pid: ev.pid,
            summary: `[UNSAFE] ${ev.type}`,
          });
        }

        if (mode !== "unsafe" && safeEvents[i]) {
          const ev = safeEvents[i];
          setSafeLane((prev) => applyEventToLane(prev, ev, false));
          appendLog({
            seq: seq++,
            type: ev.type,
            pid: ev.pid,
            summary: `[SAFE] ${ev.type}`,
          });
        }

        setCaption(`Mutex vs race step ${i + 1} of ${maxLen}.`);
        await sleepWithMode(0.9);
      }

      if (genRef.current === myGen) {
        setRunning(false);
        setCaption(
          mode === "both"
            ? "Done: Unsafe detected a race condition; Safe serialized access cleanly."
            : `${mode.toUpperCase()} run complete.`,
        );
      }
    },
    [appendLog, resetLog, setCaption, sleepWithMode],
  );

  const handleRun = useCallback(
    async (mode: "both" | "unsafe" | "safe") => {
      if (useMock) {
        const tracks = MOCK_LESSONS.L7.raceTracks;
        if (!tracks) return;
        await playEvents(mode, tracks.unsafe, tracks.safe);
        return;
      }

      setRunning(true);
      setErrorMsg(null);
      setCaption("Running real POSIX thread race demo on Linux C backend...");

      let unsafeEvents: SimEvent[] = [];
      let safeEvents: SimEvent[] = [];

      if (mode === "both" || mode === "unsafe") {
        const uRes = await runL7LiveDemo("unsafe", 2, 200);
        if (!uRes) {
          setRunning(false);
          setErrorMsg("Failed to run unsafe demo on backend.");
          return;
        }
        unsafeEvents = uRes.events;
      }

      if (mode === "both" || mode === "safe") {
        const sRes = await runL7LiveDemo("safe", 2, 200);
        if (!sRes) {
          setRunning(false);
          setErrorMsg("Failed to run safe demo on backend.");
          return;
        }
        safeEvents = sRes.events;
      }

      await playEvents(mode, unsafeEvents, safeEvents);
    },
    [playEvents, runL7LiveDemo, setCaption, useMock],
  );

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="action-bar">
        <button
          type="button"
          className="ctrl-btn primary"
          disabled={running}
          onClick={() => void handleRun("both")}
        >
          {running ? "Running..." : "Run Side-by-Side (Unsafe vs Safe)"}
        </button>
        <button
          type="button"
          className="ctrl-btn"
          disabled={running}
          onClick={() => void handleRun("unsafe")}
        >
          Unsafe Only
        </button>
        <button
          type="button"
          className="ctrl-btn"
          disabled={running}
          onClick={() => void handleRun("safe")}
        >
          Safe Only
        </button>
        <button type="button" className="ctrl-btn" onClick={resetAll}>
          Reset L7
        </button>
      </div>

      {errorMsg && (
        <div className="feedback-pill feedback-error" role="alert">
          {errorMsg}
        </div>
      )}

      <div className="l7-split">
        <section className="l7-pane l7-unsafe">
          <div className="l7-pane-head">
            <h3>Unsafe Mode (No Mutex)</h3>
            <span
              className={`invariant-badge ${
                unsafeLane.consistent === false
                  ? "inv-bad"
                  : unsafeLane.consistent === true
                    ? "inv-ok"
                    : ""
              }`}
            >
              {unsafeLane.consistent === false
                ? "✗ Race / Overlap"
                : unsafeLane.consistent === true
                  ? "✓ Consistent"
                  : "Pending"}
            </span>
          </div>
          <MutexIcon holder={null} waiters={[]} bypassed />
          <MemoryBar
            compact
            title="Unsafe Pool (1000 KB)"
            total={unsafeLane.total}
            blocks={unsafeLane.blocks}
            banner={unsafeLane.banner}
          />
        </section>

        <section className="l7-pane l7-safe">
          <div className="l7-pane-head">
            <h3>Safe Mode (Pool Mutex)</h3>
            <span
              className={`invariant-badge ${
                safeLane.consistent === false
                  ? "inv-bad"
                  : safeLane.consistent === true
                    ? "inv-ok"
                    : ""
              }`}
            >
              {safeLane.consistent === true
                ? "✓ Consistent"
                : safeLane.consistent === false
                  ? "✗ Broken"
                  : "Pending"}
            </span>
          </div>
          <MutexIcon holder={safeLane.holder} waiters={safeLane.waiters} />
          <MemoryBar
            compact
            title="Safe Pool (1000 KB)"
            total={safeLane.total}
            blocks={safeLane.blocks}
            banner={safeLane.banner}
          />
        </section>
      </div>
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={LESSON_MAP.L7}
          fallbackTitle={LESSON_MAP.L7.title}
          fallbackObjective={LESSON_MAP.L7.objective}
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onPlay={() => void handleRun("both")}
          onStep={() => void handleRun("both")}
          onReset={resetAll}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
