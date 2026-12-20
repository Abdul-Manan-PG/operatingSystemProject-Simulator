import { useState } from "react";
import {
  Bar,
  BarChart,
  CartesianGrid,
  Cell,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from "recharts";
import { EventLog } from "../components/shared/EventLog";
import { ExplainPanel } from "../components/shared/ExplainPanel";
import { Layout } from "../components/shared/Layout";
import { PlaybackControls } from "../components/shared/PlaybackControls";
import { StatsPanel } from "../components/shared/StatsPanel";
import { useSimulator } from "../hooks/useSimulator";
import type { CompareResponse, Policy } from "../types/simulator";

const POLICY_LABELS: Record<Policy, string> = {
  FIRST_FIT: "First Fit",
  BEST_FIT: "Best Fit",
  WORST_FIT: "Worst Fit",
};

const POLICY_COLORS: Record<Policy, string> = {
  FIRST_FIT: "#38bdf8",
  BEST_FIT: "#22c55e",
  WORST_FIT: "#f59e0b",
};

export function ComparePage() {
  const {
    useMock,
    stepOnce,
    resetLesson,
    changePolicy,
    changeMode,
    changeSpeed,
    runCompare,
  } = useSimulator();

  const [seed, setSeed] = useState(42);
  const [n, setN] = useState(50);
  const [poolSize, setPoolSize] = useState(1000);
  const [autoCompact, setAutoCompact] = useState(false);
  const [loading, setLoading] = useState(false);
  const [comparison, setComparison] = useState<CompareResponse | null>(null);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const handleRun = async () => {
    setErrorMsg(null);
    const safeSeed = Math.max(0, Math.floor(seed));
    const safeN = Math.max(1, Math.min(500, Math.floor(n)));
    const safePool = Math.max(100, Math.min(1000000, Math.floor(poolSize)));
    setSeed(safeSeed);
    setN(safeN);
    setPoolSize(safePool);

    setLoading(true);
    try {
      const data = await runCompare(safeSeed, safeN, safePool, autoCompact);
      if (data === null) {
        setErrorMsg("Failed to run comparison. Ensure the backend is running.");
      } else {
        setComparison(data);
      }
    } finally {
      setLoading(false);
    }
  };

  const handleExportCsv = () => {
    if (!comparison) return;
    const header =
      "policy,allocOk,failures,peakExtFragPct,compactions,avgAllocTimeUs,finalUsedKB,finalFreeKB";
    const rows = comparison.results.map((r) =>
      [
        r.policy,
        r.allocOk,
        r.failures,
        (r.peakExtFrag * 100).toFixed(2),
        r.compactions,
        r.avgAllocTimeUs.toFixed(2),
        r.finalUsed,
        r.finalFree,
      ].join(","),
    );
    const csv = [header, ...rows].join("\n");
    const blob = new Blob([csv], { type: "text/csv;charset=utf-8;" });
    const url = URL.createObjectURL(blob);
    const link = document.createElement("a");
    link.href = url;
    link.download = `memsim-compare-seed-${comparison.seed}-n-${comparison.n}.csv`;
    document.body.appendChild(link);
    link.click();
    document.body.removeChild(link);
    URL.revokeObjectURL(url);
  };

  const lowestFailures = comparison
    ? Math.min(...comparison.results.map((r) => r.failures))
    : null;
  const lowestFrag = comparison
    ? Math.min(...comparison.results.map((r) => r.peakExtFrag))
    : null;

  const chartData = comparison
    ? comparison.results.map((r) => ({
        policy: r.policy,
        label: POLICY_LABELS[r.policy],
        failures: r.failures,
        compactions: r.compactions,
        peakExtFragPct: Number((r.peakExtFrag * 100).toFixed(1)),
        avgAllocTimeUs: Number(r.avgAllocTimeUs.toFixed(2)),
      }))
    : [];

  const mainVisual = (
    <div className="main-visual-stack">
      <div className="compare-controls">
        <label className="compare-field">
          <span>Seed</span>
          <input
            type="number"
            min={0}
            value={seed}
            onChange={(e) => setSeed(Number(e.target.value))}
          />
        </label>
        <label className="compare-field">
          <span>Requests (N)</span>
          <input
            type="number"
            min={1}
            max={500}
            value={n}
            onChange={(e) => setN(Number(e.target.value))}
          />
        </label>
        <label className="compare-field">
          <span>Pool Size (KB)</span>
          <input
            type="number"
            min={100}
            max={1000000}
            step={100}
            value={poolSize}
            onChange={(e) => setPoolSize(Number(e.target.value))}
          />
        </label>
        <label className="compare-checkbox">
          <input
            type="checkbox"
            checked={autoCompact}
            onChange={(e) => setAutoCompact(e.target.checked)}
          />
          <span>Auto-compact</span>
        </label>
        <button
          type="button"
          className="ctrl-btn ctrl-primary"
          disabled={loading}
          onClick={() => void handleRun()}
        >
          {loading ? "Running..." : "Run Comparison"}
        </button>
        <button
          type="button"
          className="ctrl-btn"
          disabled={!comparison}
          onClick={handleExportCsv}
        >
          Export CSV
        </button>
      </div>

      {useMock && (
        <div className="phase-note">
          <strong>Mock preview mode:</strong> showing deterministic preview
          values. Connect the Ubuntu C backend for live measured{" "}
          <code>pool_run_compare()</code> timings.
        </div>
      )}

      {errorMsg && <div className="phase-note compare-error">{errorMsg}</div>}

      {!comparison ? (
        <div className="compare-empty">
          <h3>Ready to compare First Fit, Best Fit, and Worst Fit</h3>
          <p>
            Choose a seed and request count, then press{" "}
            <strong>Run Comparison</strong> to replay the exact same
            deterministic workload across all three policies (S-13).
          </p>
        </div>
      ) : (
        <>
          <div className="process-table-wrap">
            <table className="process-table compare-table">
              <thead>
                <tr>
                  <th>Policy</th>
                  <th>Alloc OK</th>
                  <th>Failures</th>
                  <th>Peak Ext Frag</th>
                  <th>Compactions</th>
                  <th>Avg Alloc (µs)</th>
                  <th>Final Used / Free</th>
                </tr>
              </thead>
              <tbody>
                {comparison.results.map((r) => (
                  <tr key={r.policy}>
                    <td>
                      <span
                        className="compare-policy-dot"
                        style={{ backgroundColor: POLICY_COLORS[r.policy] }}
                        aria-hidden="true"
                      />
                      <strong>{POLICY_LABELS[r.policy]}</strong>
                    </td>
                    <td>{r.allocOk}</td>
                    <td>
                      {r.failures}{" "}
                      {lowestFailures !== null &&
                        r.failures === lowestFailures && (
                          <span className="compare-best-badge">Lowest</span>
                        )}
                    </td>
                    <td>
                      {(r.peakExtFrag * 100).toFixed(1)}%{" "}
                      {lowestFrag !== null &&
                        Math.abs(r.peakExtFrag - lowestFrag) < 1e-6 && (
                          <span className="compare-best-badge">Lowest</span>
                        )}
                    </td>
                    <td>{r.compactions}</td>
                    <td>{r.avgAllocTimeUs.toFixed(2)}</td>
                    <td>
                      {r.finalUsed} / {r.finalFree} KB
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>

          <div className="compare-charts-grid">
            <div className="compare-chart-card">
              <h3>Allocation Failures (lower is better)</h3>
              <ResponsiveContainer width="100%" height={220}>
                <BarChart data={chartData}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
                  <XAxis dataKey="label" stroke="#cbd5e1" fontSize={12} />
                  <YAxis stroke="#cbd5e1" fontSize={12} allowDecimals={false} />
                  <Tooltip
                    contentStyle={{
                      background: "#0f172a",
                      border: "1px solid #334155",
                      borderRadius: "6px",
                      color: "#e2e8f0",
                    }}
                  />
                  <Bar dataKey="failures" name="Failures" radius={[4, 4, 0, 0]}>
                    {chartData.map((entry) => (
                      <Cell
                        key={entry.policy}
                        fill={POLICY_COLORS[entry.policy]}
                      />
                    ))}
                  </Bar>
                </BarChart>
              </ResponsiveContainer>
            </div>

            <div className="compare-chart-card">
              <h3>Peak External Fragmentation (%)</h3>
              <ResponsiveContainer width="100%" height={220}>
                <BarChart data={chartData}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
                  <XAxis dataKey="label" stroke="#cbd5e1" fontSize={12} />
                  <YAxis stroke="#cbd5e1" fontSize={12} unit="%" />
                  <Tooltip
                    contentStyle={{
                      background: "#0f172a",
                      border: "1px solid #334155",
                      borderRadius: "6px",
                      color: "#e2e8f0",
                    }}
                  />
                  <Bar
                    dataKey="peakExtFragPct"
                    name="Peak Ext Frag (%)"
                    radius={[4, 4, 0, 0]}
                  >
                    {chartData.map((entry) => (
                      <Cell
                        key={entry.policy}
                        fill={POLICY_COLORS[entry.policy]}
                      />
                    ))}
                  </Bar>
                </BarChart>
              </ResponsiveContainer>
            </div>

            <div className="compare-chart-card">
              <h3>Average Allocation Time (µs)</h3>
              <ResponsiveContainer width="100%" height={220}>
                <BarChart data={chartData}>
                  <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
                  <XAxis dataKey="label" stroke="#cbd5e1" fontSize={12} />
                  <YAxis stroke="#cbd5e1" fontSize={12} unit=" µs" />
                  <Tooltip
                    contentStyle={{
                      background: "#0f172a",
                      border: "1px solid #334155",
                      borderRadius: "6px",
                      color: "#e2e8f0",
                    }}
                  />
                  <Bar
                    dataKey="avgAllocTimeUs"
                    name="Avg Alloc (µs)"
                    radius={[4, 4, 0, 0]}
                  >
                    {chartData.map((entry) => (
                      <Cell
                        key={entry.policy}
                        fill={POLICY_COLORS[entry.policy]}
                      />
                    ))}
                  </Bar>
                </BarChart>
              </ResponsiveContainer>
            </div>
          </div>
        </>
      )}
    </div>
  );

  return (
    <Layout
      explainPanel={
        <ExplainPanel
          lesson={null}
          fallbackTitle="Compare Allocation Policies (S-13)"
          fallbackObjective="Replay the exact same deterministic seeded workload (20–200 KB requests with periodic frees) across First Fit, Best Fit, and Worst Fit, then inspect real failures, peak external fragmentation, compactions, and average allocation time."
        />
      }
      mainVisual={mainVisual}
      statsPanel={<StatsPanel />}
      eventLog={<EventLog />}
      playbackControls={
        <PlaybackControls
          onStep={() => void stepOnce()}
          onReset={() => void resetLesson("compare")}
          onChangePolicy={(p) => void changePolicy(p)}
          onChangeMode={(m) => void changeMode(m)}
          onChangeSpeed={(ms) => void changeSpeed(ms)}
        />
      }
    />
  );
}
