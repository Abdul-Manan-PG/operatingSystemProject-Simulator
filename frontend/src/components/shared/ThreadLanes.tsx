import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { ThreadStatus } from "../../types/simulator";

const STATUS_LABELS: Record<ThreadStatus, string> = {
  running: "running",
  "blocked-empty": "sleeping on empty",
  "blocked-full": "sleeping on full",
  "blocked-mutex": "waiting for mutex",
  idle: "idle",
};

interface ThreadLanesProps {
  defaultProducers?: string[];
}

export function ThreadLanes({
  defaultProducers = ["P201", "P202", "P203", "P204", "P205"],
}: ThreadLanesProps) {
  const threads = useSimulatorStore((s) => s.visual.threads);
  const mutexHolder = useSimulatorStore((s) => s.visual.mutexHolder);

  const producerNames = Array.from(
    new Set([
      ...defaultProducers,
      ...Object.keys(threads).filter((name) => name !== "Allocator"),
    ]),
  );

  const allocatorStatus: ThreadStatus = threads.Allocator ?? "idle";

  return (
    <div className="sync-card thread-lanes">
      <h3>Thread Lanes (Producers → Consumer)</h3>
      <div className="lane-list">
        {producerNames.map((name) => {
          const status: ThreadStatus = threads[name] ?? "idle";
          return (
            <div key={name} className={`lane-row lane-${status}`}>
              <span className="lane-name">{name} (producer)</span>
              <span className={`thread-chip thread-${status}`}>
                {STATUS_LABELS[status]}
                {mutexHolder === name ? " · lock" : ""}
              </span>
            </div>
          );
        })}

        <div className={`lane-row lane-consumer lane-${allocatorStatus}`}>
          <span className="lane-name">Allocator (consumer)</span>
          <span className={`thread-chip thread-${allocatorStatus}`}>
            {STATUS_LABELS[allocatorStatus]}
            {mutexHolder === "Allocator" ? " · lock" : ""}
          </span>
        </div>
      </div>
    </div>
  );
}
