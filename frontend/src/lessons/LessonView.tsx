import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { MemoryBar } from "../components/shared/MemoryBar";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { LESSON_MAP } from "../data/lessons";
import { useSimulator } from "../hooks/useSimulator";
import { useSimulatorStore } from "../store/useSimulatorStore";
import type { LessonId } from "../types/simulator";
import { L1Lesson } from "./L1Lesson";
import { L2Lesson } from "./L2Lesson";
import { L3Lesson } from "./L3Lesson";
import { L4Lesson } from "./L4Lesson";
import { L5Lesson } from "./L5Lesson";
import { L6Lesson } from "./L6Lesson";
import { L7Lesson } from "./L7Lesson";
import { SandboxPage } from "./SandboxPage";

const isLesson = (view: string): view is LessonId => view in LESSON_MAP;

function PlaceholderLessonView() {
  const activeView = useSimulatorStore((s) => s.activeView);
  const queue = useSimulatorStore((s) => s.visual.queue);
  const threads = useSimulatorStore((s) => s.visual.threads);

  const { stepOnce, resetLesson, changePolicy, changeMode, changeSpeed } =
    useSimulator();

  const lesson = isLesson(activeView) ? LESSON_MAP[activeView] : null;
  const threadEntries = Object.entries(threads);

  const mainVisual = (
    <div className="main-visual-stack">
      <MemoryBar />

      {(activeView === "L6" ||
        activeView === "L7" ||
        threadEntries.length > 0) && (
        <div className="sync-preview">
          <div className="sync-card">
            <h3>Bounded Queue (cap {queue.cap})</h3>
            <div className="queue-slots">
              {Array.from({ length: queue.cap }).map((_, idx) => (
                <div
                  key={idx}
                  className={`queue-slot ${
                    queue.items[idx] !== undefined ? "filled" : ""
                  }`}
                >
                  {queue.items[idx] !== undefined
                    ? `P${queue.items[idx]}`
                    : "empty"}
                </div>
              ))}
            </div>
            <div className="sem-badges">
              <span className="sem-badge">empty: {queue.empty}</span>
              <span className="sem-badge">full: {queue.full}</span>
            </div>
          </div>

          {threadEntries.length > 0 && (
            <div className="sync-card">
              <h3>Thread States</h3>
              <div className="thread-list">
                {threadEntries.map(([name, status]) => (
                  <span key={name} className={`thread-chip thread-${status}`}>
                    {name}: {status}
                  </span>
                ))}
              </div>
            </div>
          )}
        </div>
      )}

      {(activeView === "sandbox" || activeView === "compare") && (
        <div className="phase-note">
          <strong>
            {activeView === "sandbox" ? "Sandbox" : "Policy Comparison"}
          </strong>{" "}
          — Phase 0 shell ready. Interactive controls and Recharts comparisons
          will connect here in Phases 3 and 7.
        </div>
      )}
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={lesson}
          fallbackTitle={
            activeView === "sandbox"
              ? "Sandbox Mode"
              : "Compare Allocation Policies"
          }
          fallbackObjective={
            activeView === "sandbox"
              ? "Experiment freely with process allocations, terminations, policy switches, and compaction once F1–F6 are wired."
              : "Compare First Fit, Best Fit, and Worst Fit metrics on the same seeded workload (S-13)."
          }
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onStep={() => void stepOnce()}
          onReset={() => void resetLesson(activeView)}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}

export function LessonView() {
  const activeView = useSimulatorStore((s) => s.activeView);

  if (activeView === "L1") return <L1Lesson />;
  if (activeView === "L2") return <L2Lesson />;
  if (activeView === "L3") return <L3Lesson />;
  if (activeView === "L4") return <L4Lesson />;
  if (activeView === "L5") return <L5Lesson />;
  if (activeView === "L6") return <L6Lesson />;
  if (activeView === "L7") return <L7Lesson />;
  if (activeView === "sandbox") return <SandboxPage />;
  return <PlaceholderLessonView />;
}
