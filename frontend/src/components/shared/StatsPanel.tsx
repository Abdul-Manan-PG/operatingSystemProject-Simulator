import { useSimulatorStore } from "../../store/useSimulatorStore";

export function StatsPanel() {
  const stats = useSimulatorStore((s) => s.visual.stats);
  const queue = useSimulatorStore((s) => s.visual.queue);
  const mutexHolder = useSimulatorStore((s) => s.visual.mutexHolder);
  const fragPct = Math.round(stats.extFrag * 1000) / 10;

  return (
    <div className="stats-panel">
      <h2>Statistics</h2>
      <div className="stats-grid">
        <div className="stat-card">
          <span className="stat-label">Used</span>
          <span className="stat-value">{stats.used} KB</span>
        </div>
        <div className="stat-card">
          <span className="stat-label">Free</span>
          <span className="stat-value">{stats.free} KB</span>
        </div>
        <div className="stat-card">
          <span className="stat-label">Free Blocks</span>
          <span className="stat-value">{stats.freeBlocks}</span>
        </div>
        <div className="stat-card">
          <span className="stat-label">Largest Free</span>
          <span className="stat-value">{stats.largestFree} KB</span>
        </div>
        <div className="stat-card">
          <span className="stat-label">Alloc OK / Fail</span>
          <span className="stat-value">
            {stats.allocOk} / {stats.allocFail}
          </span>
        </div>
        <div className="stat-card">
          <span className="stat-label">Compactions</span>
          <span className="stat-value">{stats.compactions}</span>
        </div>
      </div>

      <div className="frag-meter">
        <div className="frag-header">
          <span>External Fragmentation</span>
          <strong>{fragPct.toFixed(1)}%</strong>
        </div>
        <div className="frag-track">
          <div
            className="frag-fill"
            style={{ width: `${Math.min(100, Math.max(0, fragPct))}%` }}
          />
        </div>
      </div>

      <div className="sync-mini">
        <span>
          Queue: <strong>{queue.depth}/{queue.cap}</strong> (empty={queue.empty}, full={queue.full})
        </span>
        <span>
          Mutex: <strong>{mutexHolder ?? "unlocked"}</strong>
        </span>
      </div>
    </div>
  );
}
