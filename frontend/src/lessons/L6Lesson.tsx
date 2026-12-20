import { useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { QueueView } from "../components/shared/QueueView";
import { SemaphorePanel } from "../components/shared/SemaphorePanel";
import { StatsPanel } from "../components/shared/StatsPanel";
import { ThreadLanes } from "../components/shared/ThreadLanes";
import { LESSON_MAP } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";

export function L6Lesson() {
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

  const [pidInput, setPidInput] = useState(206);
  const [sizeInput, setSizeInput] = useState(100);
  const [holdInput, setHoldInput] = useState(2000);
  const [busy, setBusy] = useState(false);
  const [feedback, setFeedback] = useState<{
    kind: "ok" | "error" | "info";
    text: string;
  } | null>(null);

  const handleLaunchFive = async () => {
    setBusy(true);
    setFeedback(null);

    const batch = [
      { pid: 201, size: 120, holdMs: 2500 },
      { pid: 202, size: 140, holdMs: 2600 },
      { pid: 203, size: 110, holdMs: 2700 },
      { pid: 204, size: 150, holdMs: 2800 },
      { pid: 205, size: 130, holdMs: 2900 },
    ];

    const results = await Promise.all(
      batch.map((p) => allocateProcess(p.pid, p.size, p.holdMs)),
    );
    setBusy(false);

    const okCount = results.filter((r) => r.ok).length;
    if (okCount === 5) {
      setFeedback({
        kind: "ok",
        text: "Spawned 5 concurrent producer threads (P201–P205) into capacity-3 queue.",
      });
    } else {
      const firstErr = results.find((r) => !r.ok)?.error;
      setFeedback({
        kind: "error",
        text: `Only ${okCount}/5 spawned. ${firstErr ?? "Reset S-07 and try again."}`,
      });
    }
  };

  const handleSpawnOne = async (e: React.FormEvent) => {
    e.preventDefault();
    if (pidInput <= 0 || sizeInput <= 0 || holdInput < 0) {
      setFeedback({
        kind: "error",
        text: "PID and size must be > 0, hold ms must be >= 0.",
      });
      return;
    }

    setBusy(true);
    setFeedback(null);
    const res = await allocateProcess(pidInput, sizeInput, holdInput);
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? "Failed to spawn process thread.",
      });
      return;
    }
    setFeedback({
      kind: "info",
      text: `Spawned producer thread P${pidInput} (${sizeInput} KB, hold=${holdInput} ms).`,
    });
    setPidInput((prev) => prev + 1);
  };

  const handleReset = () => {
    setFeedback(null);
    setPidInput(206);
    void resetLesson(activeView);
  };

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="action-bar">
        <button
          type="button"
          className="ctrl-btn primary"
          disabled={busy || useMock}
          onClick={() => void handleLaunchFive()}
        >
          {busy ? "Launching..." : "Launch 5 Processes (S-07)"}
        </button>

        <button type="button" className="ctrl-btn" onClick={handleReset}>
          Reset S-07 (Cap 3)
        </button>
      </div>

      <form className="action-bar" onSubmit={(e) => void handleSpawnOne(e)}>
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
        <label className="ctrl-label">
          Hold (ms)
          <input
            className="num-input"
            type="number"
            min={0}
            max={60000}
            step={250}
            value={holdInput}
            onChange={(e) => setHoldInput(Number(e.target.value))}
          />
        </label>
        <button type="submit" className="ctrl-btn" disabled={busy || useMock}>
          Spawn Producer
        </button>
      </form>

      {useMock && (
        <div className="phase-note">
          Mock mode active: press <strong>Play</strong> or <strong>Step</strong>{" "}
          to replay S-07, or connect the Linux C backend to run real POSIX
          producer threads and counting semaphores.
        </div>
      )}

      {feedback && (
        <div className={`feedback-pill feedback-${feedback.kind}`} role="status">
          {feedback.text}
        </div>
      )}

      <div className="l6-sync-grid">
        <SemaphorePanel />
        <QueueView />
      </div>

      <ThreadLanes />
      <MemoryBar compact />
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={LESSON_MAP.L6}
          fallbackTitle={LESSON_MAP.L6.title}
          fallbackObjective={LESSON_MAP.L6.objective}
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
