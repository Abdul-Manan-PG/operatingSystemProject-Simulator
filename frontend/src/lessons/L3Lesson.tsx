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
import type { VBlock } from "../types/simulator";

interface PresetDef {
  id: "L3-none" | "L3-left" | "L3-right" | "L3-both";
  label: string;
  hint: string;
  defaultPid: number;
  blocks: VBlock[];
}

const L3_PRESETS: PresetDef[] = [
  {
    id: "L3-none",
    label: "No Free Neighbour (S-04)",
    hint: "S-04 sequence: Terminate P2 (no merge), then P1 (merge right), then P3 (merge both to 1000 KB).",
    defaultPid: 2,
    blocks: [
      { id: 1, start: 0, size: 100, state: "USED", pid: 1 },
      { id: 2, start: 100, size: 100, state: "USED", pid: 2 },
      { id: 3, start: 200, size: 100, state: "USED", pid: 3 },
      { id: 4, start: 300, size: 700, state: "FREE", pid: 0 },
    ],
  },
  {
    id: "L3-left",
    label: "Left Free",
    hint: "Click P2 and Terminate to watch it merge left with FREE (0–99) into 0–199 (200 KB).",
    defaultPid: 2,
    blocks: [
      { id: 1, start: 0, size: 100, state: "FREE", pid: 0 },
      { id: 2, start: 100, size: 100, state: "USED", pid: 2 },
      { id: 3, start: 200, size: 100, state: "USED", pid: 3 },
      { id: 4, start: 300, size: 700, state: "FREE", pid: 0 },
    ],
  },
  {
    id: "L3-right",
    label: "Right Free",
    hint: "Click P1 and Terminate to watch it merge right with FREE (100–199) into 0–199 (200 KB).",
    defaultPid: 1,
    blocks: [
      { id: 1, start: 0, size: 100, state: "USED", pid: 1 },
      { id: 2, start: 100, size: 100, state: "FREE", pid: 0 },
      { id: 3, start: 200, size: 100, state: "USED", pid: 3 },
      { id: 4, start: 300, size: 700, state: "FREE", pid: 0 },
    ],
  },
  {
    id: "L3-both",
    label: "Both Free (100+50+70)",
    hint: "Click P2 and Terminate to watch all three merge into one 220 KB block (100 + 50 + 70 = 220 KB).",
    defaultPid: 2,
    blocks: [
      { id: 1, start: 0, size: 100, state: "FREE", pid: 0 },
      { id: 2, start: 100, size: 50, state: "USED", pid: 2 },
      { id: 3, start: 150, size: 70, state: "FREE", pid: 0 },
      { id: 4, start: 220, size: 180, state: "USED", pid: 3 },
      { id: 5, start: 400, size: 600, state: "FREE", pid: 0 },
    ],
  },
];

export function L3Lesson() {
  const activeView = useSimulatorStore((s) => s.activeView);
  const loadInitialState = useSimulatorStore((s) => s.loadInitialState);
  const setCaption = useSimulatorStore((s) => s.setCaption);

  const {
    useMock,
    stepOnce,
    resetLesson,
    changePolicy,
    changeMode,
    changeSpeed,
    terminateProcess,
    loadScenario,
  } = useSimulator();

  const [activePreset, setActivePreset] = useState<PresetDef["id"]>("L3-none");
  const [selectedPid, setSelectedPid] = useState<number | null>(2);
  const [manualPid, setManualPid] = useState(2);
  const [busy, setBusy] = useState(false);
  const [feedback, setFeedback] = useState<{
    kind: "ok" | "error" | "info";
    text: string;
  } | null>(null);

  const currentPreset =
    L3_PRESETS.find((p) => p.id === activePreset) ?? L3_PRESETS[0];

  const handleLoadPreset = async (preset: PresetDef) => {
    setActivePreset(preset.id);
    setSelectedPid(preset.defaultPid);
    setManualPid(preset.defaultPid);
    setFeedback(null);

    if (useMock) {
      loadInitialState(1000, preset.blocks, "FIRST_FIT");
      setCaption(`${preset.label} loaded (Mock preview). Use Play/Step for S-04 sequence.`);
      return;
    }

    const ok = await loadScenario(preset.id);
    if (!ok) {
      setFeedback({
        kind: "error",
        text: `Failed to load preset ${preset.id} from backend.`,
      });
    }
  };

  const handleTerminate = async (pid: number) => {
    if (pid <= 0) {
      setFeedback({
        kind: "error",
        text: "PID must be a positive integer.",
      });
      return;
    }

    setBusy(true);
    setFeedback(null);
    const res = await terminateProcess(pid);
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? `Could not terminate P${pid}.`,
      });
      return;
    }

    setFeedback({
      kind: "ok",
      text: `Terminated P${pid} (${res.blocksFreed ?? 1} block(s) freed & coalesced).`,
    });
    if (selectedPid === pid) {
      setSelectedPid(null);
    }
  };

  const handleReset = () => {
    setFeedback(null);
    setActivePreset("L3-none");
    setSelectedPid(2);
    setManualPid(2);
    void resetLesson(activeView);
  };

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="preset-bar" role="group" aria-label="Coalescing presets">
        {L3_PRESETS.map((preset) => (
          <button
            key={preset.id}
            type="button"
            className={`ctrl-btn preset-btn ${
              activePreset === preset.id ? "preset-active" : ""
            }`}
            onClick={() => void handleLoadPreset(preset)}
          >
            {preset.label}
          </button>
        ))}
      </div>

      <div className="action-bar">
        <button
          type="button"
          className="ctrl-btn primary"
          disabled={busy || useMock || selectedPid === null}
          onClick={() => {
            if (selectedPid !== null) {
              void handleTerminate(selectedPid);
            }
          }}
        >
          {busy
            ? "Terminating..."
            : selectedPid !== null
              ? `Terminate P${selectedPid}`
              : "Click a USED block"}
        </button>

        <label className="ctrl-label">
          PID
          <input
            className="num-input"
            type="number"
            min={1}
            value={manualPid}
            onChange={(e) => setManualPid(Number(e.target.value))}
          />
        </label>
        <button
          type="button"
          className="ctrl-btn"
          disabled={busy || useMock}
          onClick={() => void handleTerminate(manualPid)}
        >
          Terminate PID
        </button>
        <button type="button" className="ctrl-btn" onClick={handleReset}>
          Reset S-04
        </button>
      </div>

      <div className="phase-note">{currentPreset.hint}</div>

      {useMock && (
        <div className="phase-note">
          Mock mode active: press <strong>Play</strong> or <strong>Step</strong>{" "}
          to replay S-04, or connect the Linux C backend to test all 4 presets,
          double free, and unknown PIDs (e.g. `999`).
        </div>
      )}

      {feedback && (
        <div className={`feedback-pill feedback-${feedback.kind}`} role="status">
          {feedback.text}
        </div>
      )}

      <MemoryBar
        selectedPid={selectedPid}
        onSelectBlock={(b) => {
          if (b.state === "USED") {
            setSelectedPid(b.pid);
            setManualPid(b.pid);
          }
        }}
      />
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={LESSON_MAP.L3}
          fallbackTitle={LESSON_MAP.L3.title}
          fallbackObjective={LESSON_MAP.L3.objective}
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
