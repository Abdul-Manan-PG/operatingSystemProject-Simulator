import { useSimulatorStore } from "../../store/useSimulatorStore";

export function SemaphorePanel() {
  const queue = useSimulatorStore((s) => s.visual.queue);
  const emptyZero = queue.empty === 0;
  const fullZero = queue.full === 0;

  return (
    <div className="sync-card semaphore-panel">
      <h3>Counting Semaphores</h3>
      <div className="sem-grid">
        <div className={`sem-card ${emptyZero ? "sem-zero" : ""}`}>
          <span className="sem-name">empty (free slots)</span>
          <span className="sem-value">{queue.empty}</span>
          <span className="sem-hint">
            {emptyZero ? "FULL — producers block" : "producers may enqueue"}
          </span>
        </div>

        <div className={`sem-card ${fullZero ? "sem-zero" : ""}`}>
          <span className="sem-name">full (queued items)</span>
          <span className="sem-value">{queue.full}</span>
          <span className="sem-hint">
            {fullZero ? "EMPTY — consumer blocks" : "allocator may dequeue"}
          </span>
        </div>
      </div>
    </div>
  );
}
