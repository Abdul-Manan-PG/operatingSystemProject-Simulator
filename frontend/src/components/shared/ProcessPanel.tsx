import { useState } from "react";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { AllocateResult, TerminateResult } from "../../types/simulator";

interface ProcessPanelProps {
  useMock: boolean;
  onCreate: (pid: number, size: number) => Promise<AllocateResult>;
  onTerminate: (pid: number) => Promise<TerminateResult>;
  defaultPid?: number;
}

export function ProcessPanel({
  useMock,
  onCreate,
  onTerminate,
  defaultPid = 101,
}: ProcessPanelProps) {
  const processes = useSimulatorStore((s) => s.visual.processes);

  const [pidInput, setPidInput] = useState(defaultPid);
  const [sizeInput, setSizeInput] = useState(150);
  const [killPid, setKillPid] = useState(999);
  const [busy, setBusy] = useState(false);
  const [feedback, setFeedback] = useState<{
    kind: "ok" | "error" | "info";
    text: string;
  } | null>(null);

  const handleCreate = async (e: React.FormEvent) => {
    e.preventDefault();
    if (pidInput <= 0 || sizeInput <= 0) {
      setFeedback({
        kind: "error",
        text: "PID and size must both be positive integers.",
      });
      return;
    }

    setBusy(true);
    setFeedback(null);
    const res = await onCreate(pidInput, sizeInput);
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? "Create process failed.",
      });
      return;
    }

    if (res.queued) {
      setFeedback({
        kind: "info",
        text: `Queued P${pidInput} (${sizeInput} KB) via producer thread.`,
      });
      setPidInput((prev) => prev + 1);
    } else if (res.allocated) {
      setFeedback({
        kind: "ok",
        text: `Created P${pidInput} (${sizeInput} KB) at ${res.start}–${(res.start ?? 0) + sizeInput - 1}.`,
      });
      setPidInput((prev) => prev + 1);
    } else {
      setFeedback({
        kind: "error",
        text: `Failed (${res.reason ?? "FAILED"}) for P${pidInput} (${sizeInput} KB).`,
      });
    }
  };

  const handleTerminate = async (pid: number) => {
    if (pid <= 0) {
      setFeedback({ kind: "error", text: "PID must be a positive integer." });
      return;
    }
    setBusy(true);
    setFeedback(null);
    const res = await onTerminate(pid);
    setBusy(false);

    if (!res.ok) {
      setFeedback({
        kind: "error",
        text: res.error ?? `Failed to terminate P${pid}.`,
      });
      return;
    }

    setFeedback({
      kind: "ok",
      text: `Terminated P${pid} (${res.blocksFreed ?? 0} block(s) freed).`,
    });
  };

  return (
    <div className="process-panel">
      <h3>Process Table ({processes.length})</h3>

      <form className="action-bar" onSubmit={(e) => void handleCreate(e)}>
        <label className="ctrl-label">
          PID
          <input
            className="num-input"
            type="number"
            min={1}
            value={pidInput}
            onChange={(e) => setPidInput(Number(e.target.value))}
          />
        </label>
        <label className="ctrl-label">
          Size (KB)
          <input
            className="num-input"
            type="number"
            min={1}
            value={sizeInput}
            onChange={(e) => setSizeInput(Number(e.target.value))}
          />
        </label>
        <button type="submit" className="ctrl-btn primary" disabled={busy || useMock}>
          Create Process
        </button>

        <label className="ctrl-label">
          Kill PID
          <input
            className="num-input"
            type="number"
            min={1}
            value={killPid}
            onChange={(e) => setKillPid(Number(e.target.value))}
          />
        </label>
        <button
          type="button"
          className="ctrl-btn"
          disabled={busy || useMock}
          onClick={() => void handleTerminate(killPid)}
        >
          Terminate
        </button>
      </form>

      {feedback && (
        <div className={`feedback-pill feedback-${feedback.kind}`} role="status">
          {feedback.text}
        </div>
      )}

      <div className="process-table-wrap">
        <table className="process-table">
          <thead>
            <tr>
              <th>PID</th>
              <th>Size</th>
              <th>State</th>
              <th>Address Range</th>
              <th>Action</th>
            </tr>
          </thead>
          <tbody>
            {processes.length === 0 ? (
              <tr>
                <td colSpan={5} className="proc-empty">
                  No tracked processes yet.
                </td>
              </tr>
            ) : (
              processes.map((p) => (
                <tr key={p.pid}>
                  <td>
                    <strong>P{p.pid}</strong>
                  </td>
                  <td>{p.size} KB</td>
                  <td>
                    <span className={`proc-state proc-${p.state}`}>
                      {p.state}
                    </span>
                  </td>
                  <td>
                    {p.start >= 0 ? `${p.start}–${p.start + p.size - 1}` : "—"}
                  </td>
                  <td>
                    <button
                      type="button"
                      className="ctrl-btn small-btn"
                      disabled={busy || useMock || p.state === "terminated"}
                      onClick={() => void handleTerminate(p.pid)}
                    >
                      Terminate
                    </button>
                  </td>
                </tr>
              ))
            )}
          </tbody>
        </table>
      </div>
    </div>
  );
}
