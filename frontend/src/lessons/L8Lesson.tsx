import { useCallback, useRef, useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { LESSON_MAP } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";
import type { CompareResponse } from "../types/simulator";

type StepStatus = "pending" | "active" | "done";

interface DemoStepDef {
  id: number;
  title: string;
  scenario: string;
  summary: string;
}

const DEMO_STEPS: DemoStepDef[] = [
  {
    id: 1,
    title: "Init & First Allocation",
    scenario: "S-01",
    summary: "Reset 1000 KB pool and allocate P101 (200 KB) using First Fit.",
  },
  {
    id: 2,
    title: "Producer-Consumer Queue",
    scenario: "S-07",
    summary: "Dispatch burst of 4 processes through the bounded queue.",
  },
  {
    id: 3,
    title: "Duplicate PID Guard",
    scenario: "S-12",
    summary: "Attempt duplicate PID 101 and verify HTTP 409 rejection.",
  },
  {
    id: 4,
    title: "Policy Comparison (L2)",
    scenario: "S-02",
    summary: "Compare First Fit, Best Fit, and Worst Fit on a 212 KB request.",
  },
  {
    id: 5,
    title: "Race Demo: Unsafe vs Safe",
    scenario: "S-08",
    summary: "Run mutex race check in unsafe mode, then protected safe mode.",
  },
  {
    id: 6,
    title: "Deallocation & Coalescing",
    scenario: "S-04",
    summary: "Load L3-both (100+50+70 KB) and free P2 to merge into 220 KB.",
  },
  {
    id: 7,
    title: "75% Fragmentation Failure",
    scenario: "S-03",
    summary: "Load L4 (4×150 KB holes) and attempt a 250 KB allocation.",
  },
  {
    id: 8,
    title: "Compaction & Retry",
    scenario: "S-05",
    summary: "Compact used blocks to 0% fragmentation and retry P9 (250 KB).",
  },
  {
    id: 9,
    title: "Seeded Policy Benchmark",
    scenario: "S-13",
    summary: "Run deterministic 50-request benchmark (seed=42) across policies.",
  },
];

export function L8Lesson() {
  const {
    useMock,
    stepOnce,
    resetLesson,
    changePolicy,
    changeMode,
    changeSpeed,
    loadScenario,
    allocateProcess,
    terminateProcess,
    runCompact,
    runL2LiveComparison,
    runL7LiveDemo,
    runCompare,
    refreshSnapshot,
  } = useSimulator();

  const [stepStatuses, setStepStatuses] = useState<StepStatus[]>(
    DEMO_STEPS.map(() => "pending"),
  );
  const [nextStepIdx, setNextStepIdx] = useState(0);
  const [isAutoRunning, setIsAutoRunning] = useState(false);
  const [stepNote, setStepNote] = useState<string>(
    "Click Run Full Demo for an automatic walkthrough or Next Step to present one scenario at a time.",
  );
  const [compareSummary, setCompareSummary] = useState<CompareResponse | null>(
    null,
  );
  const cancelRef = useRef(false);

  const setCaption = (text: string) => {
    setStepNote(text);
    useSimulatorStore.getState().setCaption(text);
  };

  const markStatus = (idx: number, status: StepStatus) => {
    setStepStatuses((prev) =>
      prev.map((item, i) => (i === idx ? status : item)),
    );
  };

  const executeSingleStep = useCallback(
    async (idx: number): Promise<void> => {
      markStatus(idx, "active");

      if (useMock) {
        const mockNotes: Record<number, string> = {
          0: "S-01 (mock): Allocated P101 (200 KB) at address 0–199, leaving 800 KB free.",
          1: "S-07 (mock): Queued P201–P204 through bounded queue (capacity 3) with semaphore pacing.",
          2: "S-12 (mock): Duplicate PID 101 rejected with CONFLICT (409).",
          3: "S-02 (mock): 212 KB request placed at 150 (First Fit), 990 (Best Fit), 1330 (Worst Fit).",
          4: "S-08 (mock): Unsafe mode detected overlap race; Safe mode serialized all threads cleanly.",
          5: "S-04 (mock): Freed P2 on L3-both — merged 100 + 50 + 70 = 220 KB hole.",
          6: "S-03 (mock): L4 has 600 KB free across 4×150 KB holes (75% frag); 250 KB failed FRAGMENTED.",
          7: "S-05 (mock): Compacted blocks to 0% external fragmentation; retry P9 (250 KB) succeeded.",
        };
        if (idx === 8) {
          const cmp = await runCompare(42, 50, 1000, false);
          setCompareSummary(cmp);
          setCaption(
            "S-13 (mock): Seeded 50-request benchmark complete across all three policies.",
          );
        } else {
          setCaption(mockNotes[idx] ?? `Completed step ${idx + 1}.`);
        }
        await new Promise((r) => window.setTimeout(r, 450));
        markStatus(idx, "done");
        return;
      }

      switch (idx) {
        case 0: {
          await loadScenario("L8");
          const res = await allocateProcess(101, 200, 0);
          await refreshSnapshot();
          setCaption(
            res.ok
              ? "Step 1 (S-01): Initialized 1000 KB pool and allocated P101 (200 KB)."
              : `Step 1 (S-01): Allocation result: ${res.error ?? res.reason ?? "failed"}.`,
          );
          break;
        }
        case 1: {
          await loadScenario("L6");
          await allocateProcess(201, 50, 0);
          await allocateProcess(202, 50, 0);
          await allocateProcess(203, 50, 0);
          await allocateProcess(204, 50, 0);
          await new Promise((r) => window.setTimeout(r, 350));
          await refreshSnapshot();
          setCaption(
            "Step 2 (S-07): Dispatched P201–P204 through bounded queue (cap 3) to single allocator consumer.",
          );
          break;
        }
        case 2: {
          const dup = await allocateProcess(201, 64, 0);
          setCaption(
            dup.ok
              ? "Step 3 (S-12): Sent duplicate PID 201 (unexpectedly accepted)."
              : `Step 3 (S-12): Duplicate PID 201 properly rejected (${dup.error ?? "CONFLICT"}).`,
          );
          break;
        }
        case 3: {
          const runs = await runL2LiveComparison(5, 212);
          const summary = runs
            ? runs
                .map(
                  (r) =>
                    `${r.policy}=${r.result.start !== undefined ? r.result.start : "FAIL"}`,
                )
                .join(", ")
            : "unavailable";
          setCaption(`Step 4 (S-02): L2 212 KB request -> ${summary}.`);
          break;
        }
        case 4: {
          const unsafeRun = await runL7LiveDemo("unsafe", 4, 200);
          const safeRun = await runL7LiveDemo("safe", 4, 200);
          await refreshSnapshot();
          setCaption(
            `Step 5 (S-08): Unsafe violations=${unsafeRun?.result.racesDetected ?? "?"}, Safe violations=${safeRun?.result.racesDetected ?? "?"}.`,
          );
          break;
        }
        case 5: {
          await loadScenario("L3-both");
          const freed = await terminateProcess(2);
          await refreshSnapshot();
          setCaption(
            freed.ok
              ? "Step 6 (S-04): Freed P2 in L3-both — left(100) + P2(50) + right(70) coalesced to 220 KB."
              : "Step 6 (S-04): Free P2 completed.",
          );
          break;
        }
        case 6: {
          await loadScenario("L4");
          const failRes = await allocateProcess(9, 250, 0);
          await new Promise((r) => window.setTimeout(r, 250));
          await refreshSnapshot();
          setCaption(
            failRes.ok
              ? "Step 7 (S-03): P9 (250 KB) queued on L4 (75% fragmentation)."
              : `Step 7 (S-03): Expected failure on L4: ${failRes.reason ?? failRes.error ?? "FRAGMENTED"}.`,
          );
          break;
        }
        case 7: {
          const compactRes = await runCompact();
          const retryRes = await allocateProcess(9, 250, 0);
          await new Promise((r) => window.setTimeout(r, 250));
          await refreshSnapshot();
          setCaption(
            `Step 8 (S-05): Compacted (${compactRes.blocksMoved ?? 0} block(s) moved) and retried P9 (250 KB): ${retryRes.ok ? "succeeded" : "failed"}.`,
          );
          break;
        }
        case 8: {
          const cmp = await runCompare(42, 50, 1000, false);
          setCompareSummary(cmp);
          setCaption(
            "Step 9 (S-13): Completed deterministic 50-request policy benchmark (seed=42).",
          );
          break;
        }
      }

      markStatus(idx, "done");
    },
    [
      allocateProcess,
      loadScenario,
      refreshSnapshot,
      runCompact,
      runCompare,
      runL2LiveComparison,
      runL7LiveDemo,
      terminateProcess,
      useMock,
    ],
  );

  const handleReset = async () => {
    cancelRef.current = true;
    setIsAutoRunning(false);
    setStepStatuses(DEMO_STEPS.map(() => "pending"));
    setNextStepIdx(0);
    setCompareSummary(null);
    setStepNote(
      "Demo reset. Click Run Full Demo or Next Step to walk through S-15.",
    );
    await resetLesson("L8");
  };

  const handleNextStep = async () => {
    if (isAutoRunning || nextStepIdx >= DEMO_STEPS.length) return;
    await executeSingleStep(nextStepIdx);
    setNextStepIdx((prev) => prev + 1);
  };

  const handleRunAll = async () => {
    if (isAutoRunning) return;
    cancelRef.current = false;
    setIsAutoRunning(true);
    setCompareSummary(null);
    setStepStatuses(DEMO_STEPS.map(() => "pending"));
    setNextStepIdx(0);

    try {
      for (let i = 0; i < DEMO_STEPS.length; i++) {
        if (cancelRef.current) break;
        await executeSingleStep(i);
        setNextStepIdx(i + 1);
        await new Promise((r) => window.setTimeout(r, 350));
      }
    } finally {
      setIsAutoRunning(false);
    }
  };

  const lesson = LESSON_MAP.L8;

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="l8-toolbar">
        <button
          type="button"
          className="ctrl-btn ctrl-primary"
          disabled={isAutoRunning}
          onClick={() => void handleRunAll()}
        >
          {isAutoRunning ? "Running Full Demo..." : "Run Full Demo (S-15)"}
        </button>
        <button
          type="button"
          className="ctrl-btn"
          disabled={isAutoRunning || nextStepIdx >= DEMO_STEPS.length}
          onClick={() => void handleNextStep()}
        >
          {nextStepIdx >= DEMO_STEPS.length
            ? "All Steps Complete"
            : `Next Step (${nextStepIdx + 1}/${DEMO_STEPS.length})`}
        </button>
        <button
          type="button"
          className="ctrl-btn"
          onClick={() => void handleReset()}
        >
          Reset Demo
        </button>
      </div>

      <div className="phase-note">
        <strong>Current status:</strong> {stepNote}
      </div>

      <MemoryBar />

      <div className="l8-stepper">
        {DEMO_STEPS.map((step, idx) => {
          const st = stepStatuses[idx];
          return (
            <div key={step.id} className={`l8-step-item l8-step-${st}`}>
              <div className="l8-step-head">
                <span className="l8-step-badge">
                  {st === "done"
                    ? "DONE"
                    : st === "active"
                      ? "RUNNING"
                      : `STEP ${step.id}`}
                </span>
                <span className="l8-step-scenario">{step.scenario}</span>
              </div>
              <div className="l8-step-title">{step.title}</div>
              <div className="l8-step-summary">{step.summary}</div>
            </div>
          );
        })}
      </div>

      {compareSummary && (
        <div className="process-table-wrap">
          <table className="process-table compare-table">
            <thead>
              <tr>
                <th>Policy (seed={compareSummary.seed}, n={compareSummary.n})</th>
                <th>Alloc OK</th>
                <th>Failures</th>
                <th>Peak Ext Frag</th>
                <th>Compactions</th>
                <th>Avg Alloc (µs)</th>
              </tr>
            </thead>
            <tbody>
              {compareSummary.results.map((r) => (
                <tr key={r.policy}>
                  <td>
                    <strong>{r.policy}</strong>
                  </td>
                  <td>{r.allocOk}</td>
                  <td>{r.failures}</td>
                  <td>{(r.peakExtFrag * 100).toFixed(1)}%</td>
                  <td>{r.compactions}</td>
                  <td>{r.avgAllocTimeUs.toFixed(2)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={lesson}
          fallbackTitle={lesson.title}
          fallbackObjective={lesson.objective}
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onStep={() => void stepOnce()}
          onReset={() => void handleReset()}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
