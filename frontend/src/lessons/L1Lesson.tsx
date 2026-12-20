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

export function L1Lesson() {
  const activeView = useSimulatorStore((s) => s.activeView);
  const {
    useMock,
    stepOnce,
    resetLesson,
    changePolicy,
    changeMode,
    changeSpeed,
    allocateProcess,
  } = useSimulator();

  const [pidInput, setPidInput] = useState(101);
  const [sizeInput, setSizeInput] = useState(200);
  const [busy, setBusy] = useState(false);
  const [feedback, setFeedback] = useState<{
    kind: "ok" | "error" | "info";
    text: string;
  } | null>(null);

  const handleAllocate = async (e: React.FormEvent) => {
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
        text: `Queued P${pidInput} (${sizeInput} KB) — watch the allocator thread process it.`,
      });
      setPidInput((prev) => prev + 1);
    } else if (res.allocated) {
      setFeedback({
        kind: "ok",
        text: `Allocated P${pidInput} (${sizeInput} KB) at address ${res.start}–${(res.start ?? 0) + sizeInput - 1}.`,
      });
      setPidInput((prev) => prev + 1);
    } else {
      setFeedback({
        kind: "error",
        text: `Allocation failed (${res.reason ?? "FAILED"}) for P${pidInput} (${sizeInput} KB).`,
      });
    }
  };

  const handleReset = () => {
    setFeedback(null);
    setPidInput(101);
    void resetLesson(activeView);
  };

  const mainVisual = (
    <div className="main-visual-stack">
      <form className="action-bar" onSubmit={(e) => void handleAllocate(e)}>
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
          Size (KB)
          <input
            className="num-input"
            type="number"
            min={1}
            value={sizeInput}
            onChange={(e) => setSizeInput(Number(e.target.value))}
          />
        </label>
        <button type="submit" className="ctrl-btn primary" disabled={busy || useMock}>
          {busy ? "Allocating..." : "New Process (Allocate)"}
        </button>
        <button type="button" className="ctrl-btn" onClick={handleReset}>
          Reset 1000 KB Pool
        </button>
      </form>

      {useMock && (
        <div className="phase-note">
          Mock mode active: press <strong>Play</strong> or <strong>Step</strong>{" "}
          below to replay the recorded L1 splitting sequence, or connect the
          Linux C backend to allocate custom processes.
        </div>
      )}

      {feedback && (
        <div className={`feedback-pill feedback-${feedback.kind}`} role="status">
          {feedback.text}
        </div>
      )}

      <MemoryBar />
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={LESSON_MAP.L1}
          fallbackTitle={LESSON_MAP.L1.title}
          fallbackObjective={LESSON_MAP.L1.objective}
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
