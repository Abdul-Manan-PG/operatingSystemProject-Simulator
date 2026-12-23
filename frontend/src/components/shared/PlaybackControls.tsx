import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { PlaybackMode, Policy } from "../../types/simulator";

interface PlaybackControlsProps {
  onPlay?: () => void;
  onStep: () => void;
  onReset: () => void;
  onChangePolicy: (policy: Policy) => void;
  onChangeMode: (mode: PlaybackMode) => void;
  onChangeSpeed: (ms: number) => void;
}

export function PlaybackControls({
  onPlay,
  onStep,
  onReset,
  onChangePolicy,
  onChangeMode,
  onChangeSpeed,
}: PlaybackControlsProps) {
  const isPlaying = useSimulatorStore((s) => s.isPlaying);
  const setIsPlaying = useSimulatorStore((s) => s.setIsPlaying);
  const speedMs = useSimulatorStore((s) => s.speedMs);
  const mode = useSimulatorStore((s) => s.mode);
  const policy = useSimulatorStore((s) => s.visual.policy);
  const reduceMotion = useSimulatorStore((s) => s.reduceMotion);
  const setReduceMotion = useSimulatorStore((s) => s.setReduceMotion);

  const handlePlay = () => {
    if (mode === "step") {
      onChangeMode("play");
    }
    if (onPlay) {
      onPlay();
      return;
    }
    setIsPlaying(true);
  };

  const handlePause = () => {
    setIsPlaying(false);
  };

  const handleStep = () => {
    setIsPlaying(false);
    onChangeMode("step");
    onStep();
  };

  return (
    <div className="playback-controls">
      <div className="control-group">
        <button
          type="button"
          className="ctrl-btn ctrl-primary"
          onClick={handlePlay}
          disabled={isPlaying}
        >
          <span aria-hidden="true">&#9654;</span> Play
        </button>
        <button
          type="button"
          className="ctrl-btn"
          onClick={handlePause}
          disabled={!isPlaying}
        >
          <span aria-hidden="true">&#10074;&#10074;</span> Pause
        </button>
        <button
          type="button"
          className={`ctrl-btn ${mode === "step" ? "mode-active" : ""}`}
          onClick={handleStep}
        >
          <span aria-hidden="true">&#9197;</span> Step
        </button>
        <button
          type="button"
          className={`ctrl-btn ${mode === "fast" ? "mode-active" : ""}`}
          onClick={() => onChangeMode("fast")}
        >
          <span aria-hidden="true">&#9889;</span> Fast
        </button>
        <button type="button" className="ctrl-btn" onClick={onReset}>
          <span aria-hidden="true">&#8634;</span> Reset
        </button>
      </div>

      <div className="control-group">
        <label className="ctrl-label">
          Speed ({speedMs}ms)
          <input
            type="range"
            min={100}
            max={1500}
            step={50}
            value={speedMs}
            onChange={(e) => onChangeSpeed(Number(e.target.value))}
          />
        </label>

        <label className="ctrl-label">
          Policy
          <select
            value={policy}
            onChange={(e) => onChangePolicy(e.target.value as Policy)}
          >
            <option value="FIRST_FIT">First Fit</option>
            <option value="BEST_FIT">Best Fit</option>
            <option value="WORST_FIT">Worst Fit</option>
          </select>
        </label>

        <label className="ctrl-checkbox">
          <input
            type="checkbox"
            checked={reduceMotion}
            onChange={(e) => setReduceMotion(e.target.checked)}
          />
          Reduce motion
        </label>
      </div>
    </div>
  );
}
