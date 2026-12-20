import { useCallback, useRef, useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { LESSON_MAP, MOCK_LESSONS } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";
import type {
  Policy,
  RequestToken,
  SimEvent,
  VBlock,
} from "../types/simulator";

const POLICIES: { id: Policy; label: string }[] = [
  { id: "FIRST_FIT", label: "First Fit" },
  { id: "BEST_FIT", label: "Best Fit" },
  { id: "WORST_FIT", label: "Worst Fit" },
];

interface PolicyLaneState {
  total: number;
  blocks: VBlock[];
  requestToken: RequestToken | null;
  banner: string | null;
  scanned: number;
  chosenHole: string;
  placement: string;
  leftover: string;
}

const cloneBlocks = (blocks: VBlock[]): VBlock[] =>
  blocks.map((b) => ({ ...b, fx: undefined }));

const makeInitialLane = (): PolicyLaneState => ({
  total: MOCK_LESSONS.L2.initial.total,
  blocks: cloneBlocks(MOCK_LESSONS.L2.initial.blocks),
  requestToken: null,
  banner: null,
  scanned: 0,
  chosenHole: "—",
  placement: "—",
  leftover: "—",
});

const makeInitialLanes = (): Record<Policy, PolicyLaneState> => ({
  FIRST_FIT: makeInitialLane(),
  BEST_FIT: makeInitialLane(),
  WORST_FIT: makeInitialLane(),
});

const asNum = (v: unknown, fb = 0): number =>
  typeof v === "number" && Number.isFinite(v) ? v : fb;
const asStr = (v: unknown, fb = ""): string => (typeof v === "string" ? v : fb);
const asBool = (v: unknown): boolean => v === true;

export function L2Lesson() {
  const {
    useMock,
    changePolicy,
    changeMode,
    changeSpeed,
    runL2LiveComparison,
    sleepWithMode,
  } = useSimulator();

  const setIsPlaying = useSimulatorStore((s) => s.setIsPlaying);
  const setCaption = useSimulatorStore((s) => s.setCaption);
  const appendLog = useSimulatorStore((s) => s.appendLog);
  const resetLog = useSimulatorStore((s) => s.resetLog);

  const [pidInput, setPidInput] = useState(5);
  const [sizeInput, setSizeInput] = useState(212);
  const [lanes, setLanes] = useState<Record<Policy, PolicyLaneState>>(
    makeInitialLanes,
  );
  const [running, setRunning] = useState(false);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const runGenRef = useRef(0);

  const resetAll = useCallback(() => {
    runGenRef.current += 1;
    setRunning(false);
    setIsPlaying(false);
    setErrorMsg(null);
    setLanes(makeInitialLanes());
    resetLog();
    setCaption("S-02 loaded (1930 KB pool). Click Run All 3 Policies to compare.");
  }, [resetLog, setCaption, setIsPlaying]);

  const applyEventToLane = useCallback(
    (policy: Policy, ev: SimEvent) => {
      setLanes((prev) => {
        const lane = prev[policy];
        const next: PolicyLaneState = { ...lane };

        switch (ev.type) {
          case "REQUEST_CREATED":
            next.requestToken = { pid: ev.pid, size: asNum(ev.data.size) };
            next.banner = null;
            break;
          case "FIT_SCAN": {
            const bid = asNum(ev.data.blockId);
            const fits = asBool(ev.data.fits);
            next.scanned = lane.scanned + 1;
            next.blocks = lane.blocks.map((b) =>
              b.id === bid
                ? { ...b, fx: fits ? "scan-ok" : "scan-no" }
                : { ...b, fx: undefined },
            );
            break;
          }
          case "FIT_CHOSEN": {
            const bid = asNum(ev.data.blockId);
            next.chosenHole = `Block #${bid}`;
            next.blocks = lane.blocks.map((b) =>
              b.id === bid ? { ...b, fx: "chosen" } : { ...b, fx: undefined },
            );
            break;
          }
          case "BLOCK_SPLIT": {
            const oldId = asNum(ev.data.blockId);
            const usedId = asNum(ev.data.usedId);
            const remId = asNum(ev.data.remainderId);
            const pid = asNum(ev.data.pid, ev.pid);
            const usedSize = asNum(ev.data.usedSize);
            const remSize = asNum(ev.data.remSize);
            const idx = lane.blocks.findIndex((b) => b.id === oldId);
            if (idx >= 0) {
              const target = lane.blocks[idx];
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
                ...lane.blocks.slice(0, idx),
                ...replacement,
                ...lane.blocks.slice(idx + 1),
              ];
              next.placement = `${target.start}–${target.start + usedSize - 1}`;
              next.leftover = `${remSize} KB`;
            }
            next.requestToken = null;
            break;
          }
          case "ALLOC_FAILED":
            next.requestToken = null;
            next.banner = `${asStr(ev.data.reason)}: total free ${asNum(ev.data.totalFree)} KB, largest ${asNum(ev.data.largest)} KB`;
            next.placement = "FAILED";
            next.leftover = "—";
            break;
          default:
            break;
        }

        return { ...prev, [policy]: next };
      });
    },
    [],
  );

  const playTracks = useCallback(
    async (
      tracks: Record<Policy, SimEvent[]>,
      initialByPolicy?: Record<Policy, { total: number; blocks: VBlock[] }>,
    ) => {
      const myGen = ++runGenRef.current;
      setRunning(true);
      setIsPlaying(true);
      setErrorMsg(null);
      resetLog();

      if (initialByPolicy) {
        setLanes({
          FIRST_FIT: {
            ...makeInitialLane(),
            total: initialByPolicy.FIRST_FIT.total,
            blocks: cloneBlocks(initialByPolicy.FIRST_FIT.blocks),
          },
          BEST_FIT: {
            ...makeInitialLane(),
            total: initialByPolicy.BEST_FIT.total,
            blocks: cloneBlocks(initialByPolicy.BEST_FIT.blocks),
          },
          WORST_FIT: {
            ...makeInitialLane(),
            total: initialByPolicy.WORST_FIT.total,
            blocks: cloneBlocks(initialByPolicy.WORST_FIT.blocks),
          },
        });
      } else {
        setLanes(makeInitialLanes());
      }

      const maxLen = Math.max(
        tracks.FIRST_FIT.length,
        tracks.BEST_FIT.length,
        tracks.WORST_FIT.length,
      );

      let seqCounter = 1;
      for (let step = 0; step < maxLen; step++) {
        if (runGenRef.current !== myGen) return;

        for (const p of POLICIES) {
          const ev = tracks[p.id][step];
          if (!ev) continue;
          applyEventToLane(p.id, ev);
          if (ev.type === "FIT_SCAN" || ev.type === "FIT_CHOSEN" || ev.type === "BLOCK_SPLIT" || ev.type === "ALLOC_FAILED") {
            appendLog({
              seq: seqCounter++,
              type: ev.type,
              pid: ev.pid,
              summary: `[${p.label}] ${ev.type}${
                ev.type === "FIT_SCAN"
                  ? ` #${asNum(ev.data.blockId)} (${asBool(ev.data.fits) ? "fits" : "too small"})`
                  : ""
              }${
                ev.type === "BLOCK_SPLIT"
                  ? ` rem=${asNum(ev.data.remSize)} KB`
                  : ""
              }`,
            });
          }
        }

        setCaption(
          `Parallel scan step ${step + 1} of ${maxLen} across First, Best, and Worst Fit.`,
        );
        await sleepWithMode(1);
      }

      if (runGenRef.current === myGen) {
        setRunning(false);
        setIsPlaying(false);
        setCaption("Comparison complete. Review the leftover fragments below.");
      }
    },
    [appendLog, applyEventToLane, resetLog, setCaption, setIsPlaying, sleepWithMode],
  );

  const handleRunComparison = useCallback(async () => {
    if (useMock) {
      const tracks = MOCK_LESSONS.L2.tracks;
      if (!tracks) return;
      await playTracks(tracks);
      return;
    }

    if (pidInput <= 0 || sizeInput <= 0) {
      setErrorMsg("PID and size must both be positive integers.");
      return;
    }

    setRunning(true);
    setErrorMsg(null);
    setCaption("Running P" + pidInput + " (" + sizeInput + " KB) under all 3 policies on live C backend...");

    const runs = await runL2LiveComparison(pidInput, sizeInput);
    if (!runs || runs.length !== 3) {
      setRunning(false);
      setErrorMsg("Failed to run comparison against the live backend.");
      return;
    }

    const tracks: Record<Policy, SimEvent[]> = {
      FIRST_FIT: runs[0].events,
      BEST_FIT: runs[1].events,
      WORST_FIT: runs[2].events,
    };
    const initials: Record<Policy, { total: number; blocks: VBlock[] }> = {
      FIRST_FIT: { total: runs[0].initial.total, blocks: runs[0].initial.blocks },
      BEST_FIT: { total: runs[1].initial.total, blocks: runs[1].initial.blocks },
      WORST_FIT: { total: runs[2].initial.total, blocks: runs[2].initial.blocks },
    };

    await playTracks(tracks, initials);
  }, [pidInput, playTracks, runL2LiveComparison, setCaption, sizeInput, useMock]);

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="action-bar">
        <label className="ctrl-label">
          PID
          <input
            className="num-input"
            type="number"
            min={1}
            value={pidInput}
            disabled={useMock || running}
            onChange={(e) => setPidInput(Number(e.target.value))}
          />
        </label>
        <label className="ctrl-label">
          Size (KB)
          <input
            className="num-input"
            type="number"
            min={1}
            value={sizeInput}
            disabled={useMock || running}
            onChange={(e) => setSizeInput(Number(e.target.value))}
          />
        </label>
        <button
          type="button"
          className="ctrl-btn primary"
          disabled={running}
          onClick={() => void handleRunComparison()}
        >
          {running ? "Running..." : `Run ${sizeInput} KB (P${pidInput}) on All 3`}
        </button>
        <button type="button" className="ctrl-btn" onClick={resetAll}>
          Reset S-02
        </button>
      </div>

      {errorMsg && (
        <div className="feedback-pill feedback-error" role="alert">
          {errorMsg}
        </div>
      )}

      <div className="l2-stack">
        {POLICIES.map((p) => (
          <MemoryBar
            key={p.id}
            compact
            title={`${p.label} — 1930 KB Pool (S-02)`}
            total={lanes[p.id].total}
            blocks={lanes[p.id].blocks}
            banner={lanes[p.id].banner}
            requestToken={lanes[p.id].requestToken}
          />
        ))}
      </div>

      <div className="compare-strip" aria-label="Policy comparison summary">
        {POLICIES.map((p) => (
          <div key={p.id} className="compare-card">
            <h3>{p.label}</h3>
            <div className="compare-row">
              <span>Chosen</span>
              <strong>{lanes[p.id].chosenHole}</strong>
            </div>
            <div className="compare-row">
              <span>Placed at</span>
              <strong>{lanes[p.id].placement}</strong>
            </div>
            <div className="compare-row">
              <span>Leftover</span>
              <strong>{lanes[p.id].leftover}</strong>
            </div>
            <div className="compare-row">
              <span>Holes scanned</span>
              <strong>{lanes[p.id].scanned}</strong>
            </div>
          </div>
        ))}
      </div>
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={LESSON_MAP.L2}
          fallbackTitle={LESSON_MAP.L2.title}
          fallbackObjective={LESSON_MAP.L2.objective}
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onPlay={() => void handleRunComparison()}
          onStep={() => void handleRunComparison()}
          onReset={resetAll}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
