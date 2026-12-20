import { useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { LESSON_MAP } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";

export function L4Lesson() {
  const activeView = useSimulatorStore((s) => s.activeView);
  const stats = useSimulatorStore((s) => s.visual.stats);
  const total = useSimulatorStore((s) => s.visual.total);

  const {
    useMock,
    stepOnce,
    resetLesson,
    changePolicy,
    changeMode,
    changeSpeed,
    allocateProcess,
  } = useSimulator();

  const [pidInput, setPidInput] = useState(9);
  const [sizeInput, setSizeInput] = useState(300);
  const [busy, setBusy] = useState(false);
  const [feedback, setFeedback] = useState<{
    kind: "ok" | "error" | "info";
    text: string;
  } | null>(null);

  const handleRequest = async (e: React.FormEvent) => {
    e.preventDefault();
    if (pidInput <= 0 || sizeInput <= 0) {
      setFeedback({
        kind: "error",
        text: "PID and size must both be positive integers.",
      });
      return;
    }

    setBusy(true);
    setFeedback(null);
    const res = await allocateProcess(pidInput, sizeInput);
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? "Allocation request failed.",
      });
      return;
    }

    if (res.queued) {
      setFeedback({
        kind: "info",
        text: `Queued P${pidInput} (${sizeInput} KB) — watch the scan & failure reason.`,
      });
      setPidInput((prev) => prev + 1);
    } else if (res.allocated) {
      setFeedback({
        kind: "ok",
        text: `Allocated P${pidInput} (${sizeInput} KB) at ${res.start}–${(res.start ?? 0) + sizeInput - 1}.`,
      });
      setPidInput((prev) => prev + 1);
    } else {
      setFeedback({
        kind: "error",
        text:
          res.reason === "FRAGMENTED"
            ? `FRAGMENTED: Total free ${stats.free} KB >= ${sizeInput} KB, but largest hole is ${stats.largestFree} KB.`
            : `Failed (${res.reason ?? "FAILED"}) for P${pidInput} (${sizeInput} KB).`,
      });
    }
  };

  const handleReset = () => {
    setFeedback(null);
    setPidInput(9);
    setSizeInput(300);
    void resetLesson(activeView);
  };

  const freePct = total > 0 ? Math.min(100, (stats.free / total) * 100) : 0;
  const largestPct =
    total > 0 ? Math.min(100, (stats.largestFree / total) * 100) : 0;
  const requestPct = total > 0 ? Math.min(100, (sizeInput / total) * 100) : 0;

  const mainVisual = (
    <div className="main-visual-stack">
      <form className="action-bar" onSubmit={(e) => void handleRequest(e)}>
        <label className="ctrl-label">
          PID
          <input
            className="num-input"
            type="number"
            min={1}
            value={pidInput}
            onChange={(e) => setPidInput(Number(e.target.value))}
          />
        </label>
        <label className="ctrl-label">
          Request (KB)
          <input
            className="num-input"
            type="number"
            min={1}
            value={sizeInput}
            onChange={(e) => setSizeInput(Number(e.target.value))}
          />
        </label>
        <button type="submit" className="ctrl-btn primary" disabled={busy || useMock}>
          {busy ? "Scanning..." : `Request ${sizeInput} KB (P${pidInput})`}
        </button>
        <button type="button" className="ctrl-btn" onClick={handleReset}>
          Reset S-03
        </button>
      </form>

      {useMock && (
        <div className="phase-note">
          Mock mode active: press <strong>Play</strong> or <strong>Step</strong>{" "}
          to replay S-03 (4 × 150 KB holes rejecting P9 = 300 KB).
        </div>
      )}

      {feedback && (
        <div className={`feedback-pill feedback-${feedback.kind}`} role="status">
          {feedback.text}
        </div>
      )}

      <MemoryBar />

      <div className="bracket-card" aria-label="Total free vs largest hole comparison">
        <h3>Why did the request fail? (Total Free vs Largest Hole)</h3>
        <div className="bracket-row">
          <span className="bracket-label">
            Total Free ({stats.freeBlocks} holes)
          </span>
          <div className="bracket-track">
            <div
              className="bracket-bar bracket-total"
              style={{ width: `${freePct}%` }}
            />
          </div>
          <strong>{stats.free} KB</strong>
        </div>
        <div className="bracket-row">
          <span className="bracket-label">Requested (P{pidInput})</span>
          <div className="bracket-track">
            <div
              className="bracket-bar bracket-req"
              style={{ width: `${requestPct}%` }}
            />
          </div>
          <strong>{sizeInput} KB</strong>
        </div>
        <div className="bracket-row">
          <span className="bracket-label">Largest Single Hole</span>
          <div className="bracket-track">
            <div
              className="bracket-bar bracket-largest"
              style={{ width: `${largestPct}%` }}
            />
          </div>
          <strong>{stats.largestFree} KB</strong>
        </div>
      </div>
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={LESSON_MAP.L4}
          fallbackTitle={LESSON_MAP.L4.title}
          fallbackObjective={LESSON_MAP.L4.objective}
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onStep={() => void stepOnce()}
          onReset={handleReset}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
