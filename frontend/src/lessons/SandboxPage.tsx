import { useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { ProcessPanel } from "../components/shared/ProcessPanel";
import { StatsPanel } from "../components/shared/StatsPanel";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";
import type { Policy } from "../types/simulator";

export function SandboxPage() {
  const currentPolicy = useSimulatorStore((s) => s.visual.policy);
  const currentTotal = useSimulatorStore((s) => s.visual.total);
  const autoCompact = useSimulatorStore((s) => s.visual.autoCompact);
  const unsafeMode = useSimulatorStore((s) => s.visual.unsafe);
  const {
    useMock,
    stepOnce,
    changePolicy,
    changeMode,
    changeSpeed,
    allocateProcess,
    terminateProcess,
    runCompact,
    setAutoCompact,
    setUnsafeMode,
    initPool,
  } = useSimulator();

  const [poolSize, setPoolSize] = useState(currentTotal || 1000);
  const [poolPolicy, setPoolPolicy] = useState<Policy>(currentPolicy);
  const [selectedPid, setSelectedPid] = useState<number | null>(null);
  const [initMsg, setInitMsg] = useState<string | null>(null);

  const handleInit = async (e: React.FormEvent) => {
    e.preventDefault();
    if (poolSize <= 0 || poolSize > 1000000) {
      setInitMsg("Pool size must be between 1 and 1,000,000 KB.");
      return;
    }
    const ok = await initPool(poolSize, poolPolicy);
    setSelectedPid(null);
    setInitMsg(
      ok
        ? `Initialized ${poolSize} KB pool with ${poolPolicy}.`
        : "Could not initialize pool on backend.",
    );
  };

  const mainVisual = (
    <div className="main-visual-stack">
      <form className="action-bar" onSubmit={(e) => void handleInit(e)}>
        <label className="ctrl-label">
          Pool Size (KB)
          <input
            className="num-input"
            type="number"
            min={1}
            max={1000000}
            value={poolSize}
            onChange={(e) => setPoolSize(Number(e.target.value))}
          />
        </label>
        <label className="ctrl-label">
          Policy
          <select
            value={poolPolicy}
            onChange={(e) => setPoolPolicy(e.target.value as Policy)}
          >
            <option value="FIRST_FIT">First Fit</option>
            <option value="BEST_FIT">Best Fit</option>
            <option value="WORST_FIT">Worst Fit</option>
          </select>
        </label>
        <button type="submit" className="ctrl-btn primary" disabled={useMock}>
          Reset &amp; Init Pool
        </button>
        <button
          type="button"
          className="ctrl-btn"
          disabled={useMock}
          onClick={() => {
            void runCompact().then((res) => {
              setInitMsg(
                res.ok
                  ? `Compaction complete: ${res.blocksMoved ?? 0} block(s) relocated.`
                  : res.error ?? "Compaction failed.",
              );
            });
          }}
        >
          Compact Now
        </button>
        <label className="ctrl-checkbox">
          <input
            type="checkbox"
            checked={autoCompact}
            onChange={(e) => void setAutoCompact(e.target.checked)}
          />
          Auto-Compact
        </label>
        <label className="ctrl-checkbox">
          <input
            type="checkbox"
            checked={unsafeMode}
            onChange={(e) => void setUnsafeMode(e.target.checked)}
          />
          Unsafe Mode (L7)
        </label>
      </form>

      {initMsg && (
        <div className="feedback-pill feedback-info" role="status">
          {initMsg}
        </div>
      )}

      {useMock && (
        <div className="phase-note">
          Sandbox requires the live Linux C backend for interactive process
          creation, termination, `409` duplicate PID checks, and `404` unknown
          PID errors.
        </div>
      )}

      <MemoryBar
        selectedPid={selectedPid}
        onSelectBlock={(b) => {
          if (b.state === "USED") {
            setSelectedPid(b.pid);
          }
        }}
      />

      <ProcessPanel
        useMock={useMock}
        onCreate={allocateProcess}
        onTerminate={terminateProcess}
      />
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={null}
          fallbackTitle="Sandbox Mode"
          fallbackObjective="Create and terminate processes by PID, switch allocation policies mid-run, test duplicate PID (409) and unknown PID (404) handling, and inspect live statistics (S-11, S-12)."
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onStep={() => void stepOnce()}
          onReset={() => void initPool(poolSize, poolPolicy)}
          onChangePolicy={(p) => {
            setPoolPolicy(p);
            void changePolicy(p);
          }}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
