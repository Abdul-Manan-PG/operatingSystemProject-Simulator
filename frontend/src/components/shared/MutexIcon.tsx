interface MutexIconProps {
  holder: string | null;
  waiters: string[];
  bypassed?: boolean;
}

export function MutexIcon({ holder, waiters, bypassed = false }: MutexIconProps) {
  const statusClass = bypassed
    ? "mutex-bypassed"
    : holder
      ? "mutex-locked"
      : "mutex-unlocked";

  const statusText = bypassed
    ? "BYPASSED (NO MUTEX)"
    : holder
      ? `LOCKED by ${holder}`
      : "UNLOCKED";

  return (
    <div className={`mutex-card ${statusClass}`} role="status">
      <div className="mutex-head">
        <span className="mutex-icon-glyph" aria-hidden="true">
          {bypassed ? "!" : holder ? "LOCK" : "OPEN"}
        </span>
        <span className="mutex-label">{statusText}</span>
      </div>
      {waiters.length > 0 && (
        <div className="mutex-waiters">
          Waiting for mutex:{" "}
          <strong>{waiters.join(", ")}</strong>
        </div>
      )}
    </div>
  );
}
