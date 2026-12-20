import { useState } from "react";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { LessonMeta } from "../../types/simulator";

interface ExplainPanelProps {
  lesson: LessonMeta | null;
  fallbackTitle: string;
  fallbackObjective: string;
}

export function ExplainPanel({
  lesson,
  fallbackTitle,
  fallbackObjective,
}: ExplainPanelProps) {
  const caption = useSimulatorStore((s) => s.caption);
  const [showPrompt, setShowPrompt] = useState(true);

  return (
    <div className="explain-panel">
      <div className="explain-head">
        <h2>{lesson ? lesson.title : fallbackTitle}</h2>
        {lesson && (
          <span className="scenario-tag">Scenarios: {lesson.scenarios}</span>
        )}
      </div>

      <section className="explain-block">
        <h3>Objective</h3>
        <p>{lesson ? lesson.objective : fallbackObjective}</p>
      </section>

      {lesson && (
        <section className="explain-block predict-box">
          <button
            type="button"
            className="predict-toggle"
            onClick={() => setShowPrompt((prev) => !prev)}
          >
            {showPrompt ? "▾" : "▸"} Predict first
          </button>
          {showPrompt && <p>{lesson.predictPrompt}</p>}
        </section>
      )}

      <section className="explain-block caption-box">
        <h3>Current Step</h3>
        <p>{caption}</p>
      </section>

      {lesson && (
        <section className="explain-block takeaway-box">
          <h3>Takeaway</h3>
          <p>{lesson.takeaway}</p>
        </section>
      )}
    </div>
  );
}
