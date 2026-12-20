import { useSimulatorStore } from "../../store/useSimulatorStore";

export function EventLog() {
  const eventLog = useSimulatorStore((s) => s.eventLog);

  return (
    <div className="event-log">
      <h2>Event Log ({eventLog.length})</h2>
      <div className="event-log-list" role="log" aria-live="polite">
        {eventLog.length === 0 ? (
          <p className="log-empty">No events emitted yet.</p>
        ) : (
          [...eventLog].reverse().map((entry) => (
            <div key={entry.seq} className="log-row">
              <span className="log-seq">#{entry.seq}</span>
              <span className="log-type">{entry.type}</span>
              <span className="log-summary">{entry.summary}</span>
            </div>
          ))
        )}
      </div>
    </div>
  );
}
