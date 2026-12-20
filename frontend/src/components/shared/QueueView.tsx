import { AnimatePresence, motion } from "framer-motion";
import { useSimulatorStore } from "../../store/useSimulatorStore";

export function QueueView() {
  const queue = useSimulatorStore((s) => s.visual.queue);
  const reduceMotion = useSimulatorStore((s) => s.reduceMotion);

  const cap = queue.cap > 0 ? queue.cap : 5;

  return (
    <div className="sync-card queue-view">
      <h3>
        Bounded Request Queue ({queue.depth}/{cap})
      </h3>
      <div className="queue-slots" role="region" aria-label="Bounded request queue">
        {Array.from({ length: cap }).map((_, idx) => {
          const pid = queue.items[idx];
          const filled = pid !== undefined;
          return (
            <div
              key={idx}
              className={`queue-slot ${filled ? "filled" : ""}`}
            >
              <AnimatePresence mode="wait">
                {filled ? (
                  <motion.span
                    key={`slot-p-${pid}`}
                    initial={reduceMotion ? false : { opacity: 0, scale: 0.85 }}
                    animate={{ opacity: 1, scale: 1 }}
                    exit={reduceMotion ? undefined : { opacity: 0, scale: 0.85 }}
                    transition={{ duration: reduceMotion ? 0 : 0.18 }}
                  >
                    P{pid}
                  </motion.span>
                ) : (
                  <motion.span
                    key={`slot-empty-${idx}`}
                    initial={false}
                    animate={{ opacity: 0.65 }}
                  >
                    empty
                  </motion.span>
                )}
              </AnimatePresence>
            </div>
          );
        })}
      </div>
    </div>
  );
}
