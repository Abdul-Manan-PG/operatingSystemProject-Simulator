import { useSimulatorStore } from "../../store/useSimulatorStore";

export function StatsPanel() {
  const total = useSimulatorStore((s) => s.visual.total);
  const stats = useSimulatorStore((s) => s.visual.stats);
  const queue = useSimulatorStore((s) => s.visual.queue);
  const mutexHolder = useSimulatorStore((s) => s.visual.mutexHolder);
  const reduceMotion = useSimulatorStore((s) => s.reduceMotion);

  const fragClamped = Math.min(1, Math.max(0, stats.extFrag));
  const fragPct = Math.round(fragClamped * 1000) / 10;
  const invariantOk = stats.used + stats.free === total;

  const severity =
    fragPct >= 60 ? "High" : fragPct >= 25 ? "Moderate" : "Low";
  const gaugeColor =
    fragPct >= 60 ? "#ef4444" : fragPct >= 25 ? "#f59e0b" : "#22c55e";

  const radius = 52;
  const arcLen = Math.PI * radius;
  const dashOffset = arcLen * (1 - fragClamped);

  return (
    <div className="stats-panel">
      <div className="stats-title-row">
        <h2>Statistics</h2>
        <span
          className={`invariant-badge ${invariantOk ? "inv-ok" : "inv-bad"}`}
          title="R-M3: used + free must equal total"
        >
          {invariantOk ? "✓" : "✗"} {stats.used}+{stats.free}={total}
        </span>
      </div>

      <div className="frag-gauge-card">
        <svg
          className="frag-gauge-svg"
          viewBox="0 0 140 82"
          aria-label={`External fragmentation ${fragPct.toFixed(1)}% (${severity})`}
        >
          <path
            d="M 18 70 A 52 52 0 0 1 122 70"
            fill="none"
            stroke="#334155"
            strokeWidth="12"
            strokeLinecap="round"
          />
          <path
            d="M 18 70 A 52 52 0 0 1 122 70"
            fill="none"
            stroke={gaugeColor}
            strokeWidth="12"
            strokeLinecap="round"
            strokeDasharray={arcLen}
            strokeDashoffset={dashOffset}
            style={{
              transition: reduceMotion ? "none" : "stroke-dashoffset 0.35s ease",
            }}
          />
          <text
            x="70"
            y="58"
            textAnchor="middle"
            className="frag-gauge-value"
          >
            {fragPct.toFixed(1)}%
          </text>
          <text
            x="70"
            y="74"
            textAnchor="middle"
            className="frag-gauge-severity"
            fill={gaugeColor}
          >
            {severity} Frag
          </text>
        </svg>
        <div className="frag-formula">
          External Frag = 1 − ({stats.largestFree} / {stats.free || 0})
        </div>
      </div>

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
