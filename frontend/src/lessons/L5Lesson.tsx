import { useState } from "react";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { LESSON_MAP, MOCK_LESSONS } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";

type L5PresetId = "L5" | "L5-s06";

export function L5Lesson() {
  const autoCompact = useSimulatorStore((s) => s.visual.autoCompact);
  const loadInitialState = useSimulatorStore((s) => s.loadInitialState);
  const setAutoCompactLocal = useSimulatorStore((s) => s.setAutoCompact);
  const setCaption = useSimulatorStore((s) => s.setCaption);

  const {
    useMock,
    stepOnce,
    changePolicy,
    changeMode,
    changeSpeed,
    allocateProcess,
    runCompact,
    setAutoCompact,
    loadScenario,
  } = useSimulator();

  const [activePreset, setActivePreset] = useState<L5PresetId>("L5");
  const [busy, setBusy] = useState(false);
  const [feedback, setFeedback] = useState<{
    kind: "ok" | "error" | "info";
    text: string;
  } | null>(null);

  const handleLoadPreset = async (preset: L5PresetId) => {
    setActivePreset(preset);
    setFeedback(null);

    if (useMock) {
      if (preset === "L5") {
        loadInitialState(
          MOCK_LESSONS.L5.initial.total,
          MOCK_LESSONS.L5.initial.blocks,
          "FIRST_FIT",
        );
        setAutoCompactLocal(false);
        setCaption("S-05 loaded (Mock mode). Press Play/Step to replay compaction.");
      } else {
        loadInitialState(
          MOCK_LESSONS.L4.initial.total,
          MOCK_LESSONS.L4.initial.blocks,
          "FIRST_FIT",
        );
        setAutoCompactLocal(true);
        setCaption("S-06 preview loaded (connect Linux backend to run live fail → compact → retry).");
      }
      return;
    }

    const ok = await loadScenario(preset);
    if (!ok) {
      setFeedback({
        kind: "error",
        text: `Failed to load preset ${preset} from backend.`,
      });
    }
  };

  const handleCompact = async () => {
    setBusy(true);
    setFeedback(null);
    const res = await runCompact();
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? "Compaction failed.",
      });
      return;
    }

    const moved = res.blocksMoved ?? 0;
    setFeedback({
      kind: "ok",
      text:
        moved > 0
          ? `${moved} block(s) relocated — external fragmentation restored to 0.0%.`
          : "Pool is already compact (0 blocks relocated).",
    });
  };

  const handleS06Request = async () => {
    setBusy(true);
    setFeedback(null);
    const res = await allocateProcess(9, 300);
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? "Request failed.",
      });
      return;
    }

    if (res.queued) {
      setFeedback({
        kind: "info",
        text: `Queued P9 (300 KB)${
          autoCompact ? " — watch FRAGMENTED → auto-compact → retry!" : "."
        }`,
      });
    } else if (res.allocated) {
      setFeedback({
        kind: "ok",
        text: `P9 (300 KB) succeeded at ${res.start}–${(res.start ?? 0) + 299}${
          autoCompact ? " after auto-compaction retry." : "."
        }`,
      });
    } else {
      setFeedback({
        kind: "error",
        text: `P9 (300 KB) failed: ${res.reason ?? "FAILED"}. Enable Auto-Compact or click Compact Now.`,
      });
    }
  };

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="preset-bar" role="group" aria-label="Compaction presets">
        <button
          type="button"
          className={`ctrl-btn preset-btn ${
            activePreset === "L5" ? "preset-active" : ""
          }`}
          onClick={() => void handleLoadPreset("L5")}
        >
          S-05: Manual Compaction (600 KB)
        </button>
        <button
          type="button"
          className={`ctrl-btn preset-btn ${
            activePreset === "L5-s06" ? "preset-active" : ""
          }`}
          onClick={() => void handleLoadPreset("L5-s06")}
        >
          S-06: Fail → Compact → Retry (1000 KB)
        </button>
      </div>

      <div className="action-bar">
        <button
          type="button"
          className="ctrl-btn primary"
          disabled={busy || useMock}
          onClick={() => void handleCompact()}
        >
          {busy ? "Working..." : "Compact Now"}
        </button>

        <label className="ctrl-checkbox">
          <input
            type="checkbox"
            checked={autoCompact}
            onChange={(e) => void setAutoCompact(e.target.checked)}
          />
          Auto-Compact on FRAGMENTED
        </label>

        {activePreset === "L5-s06" && (
          <button
            type="button"
            className="ctrl-btn"
            disabled={busy || useMock}
            onClick={() => void handleS06Request()}
          >
            Request 300 KB (P9)
          </button>
        )}

        <button
          type="button"
          className="ctrl-btn"
          onClick={() => void handleLoadPreset(activePreset)}
        >
          Reset
        </button>
      </div>

      <div className="phase-note">
        {activePreset === "L5"
          ? "S-05: 600 KB pool starts at 33.3% fragmentation. Click Compact Now to slide P2 (150→100) and P3 (300→180), consolidating 360 KB free at 240–599."
          : "S-06: Four 150 KB holes with Auto-Compact ON. Click Request 300 KB (P9) to watch: FRAGMENTED fail → automatic compaction → retry succeeds at 400–699."}
      </div>

      {useMock && (
        <div className="phase-note">
          Mock mode active: press <strong>Play</strong> or <strong>Step</strong>{" "}
          to replay S-05, or connect the Linux C backend to test live manual and
          automatic compaction.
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
          lesson={LESSON_MAP.L5}
          fallbackTitle={LESSON_MAP.L5.title}
          fallbackObjective={LESSON_MAP.L5.objective}
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onStep={() => void stepOnce()}
          onReset={() => void handleLoadPreset(activePreset)}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
