import { AnimatePresence, motion } from "framer-motion";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type {
  BlockFx,
  FailedRequestInfo,
  RequestToken,
  VBlock,
} from "../../types/simulator";

const FX_LABELS: Record<BlockFx, string> = {
  "scan-ok": "fits",
  "scan-no": "too small",
  chosen: "chosen",
  moving: "moving",
  merging: "merging",
  race: "RACE!",
};

interface MemoryBarProps {
  title?: string;
  total?: number;
  blocks?: VBlock[];
  banner?: string | null;
  requestToken?: RequestToken | null;
  mergeLabel?: string | null;
  moveLabel?: string | null;
  failedRequest?: FailedRequestInfo | null;
  selectedPid?: number | null;
  onSelectBlock?: (block: VBlock) => void;
  compact?: boolean;
}

export function MemoryBar(props: MemoryBarProps) {
  const storeTotal = useSimulatorStore((s) => s.visual.total);
  const storeBlocks = useSimulatorStore((s) => s.visual.blocks);
  const storeBanner = useSimulatorStore((s) => s.visual.banner);
  const storeToken = useSimulatorStore((s) => s.requestToken);
  const storeMergeLabel = useSimulatorStore((s) => s.mergeLabel);
  const storeMoveLabel = useSimulatorStore((s) => s.moveLabel);
  const storeFailed = useSimulatorStore((s) => s.failedRequest);
  const reduceMotion = useSimulatorStore((s) => s.reduceMotion);

  const total = props.total ?? storeTotal;
  const blocks = props.blocks ?? storeBlocks;
  const banner = props.banner !== undefined ? props.banner : storeBanner;
  const requestToken =
    props.requestToken !== undefined ? props.requestToken : storeToken;
  const mergeLabel =
    props.mergeLabel !== undefined ? props.mergeLabel : storeMergeLabel;
  const moveLabel =
    props.moveLabel !== undefined ? props.moveLabel : storeMoveLabel;
  const failedRequest =
    props.failedRequest !== undefined ? props.failedRequest : storeFailed;
  const title = props.title ?? `Memory Map (${total} KB)`;
  const safeTotal = total > 0 ? total : 1;

  return (
    <div className={`memory-bar-wrapper ${props.compact ? "compact" : ""}`}>
      <div className="memory-header">
        <h2>{title}</h2>
        <span className="legend">
          <span className="legend-item">
            <span className="swatch swatch-used" /> USED
          </span>
          <span className="legend-item">
            <span className="swatch swatch-free" /> FREE
          </span>
        </span>
      </div>

      <AnimatePresence>
        {requestToken && (
          <motion.div
            key={`req-${requestToken.pid}-${requestToken.size}`}
            className="request-token"
            initial={reduceMotion ? false : { opacity: 0, y: -12 }}
            animate={{ opacity: 1, y: 0 }}
            exit={reduceMotion ? undefined : { opacity: 0, y: 8 }}
            transition={{ duration: reduceMotion ? 0 : 0.22 }}
          >
            Incoming Request: <strong>P{requestToken.pid}</strong> ·{" "}
            <strong>{requestToken.size} KB</strong>
          </motion.div>
        )}
      </AnimatePresence>

      <AnimatePresence>
        {mergeLabel && (
          <motion.div
            key={`merge-${mergeLabel}`}
            className="merge-equation-pill"
            initial={reduceMotion ? false : { opacity: 0, scale: 0.94 }}
            animate={{ opacity: 1, scale: 1 }}
            exit={reduceMotion ? undefined : { opacity: 0, scale: 0.96 }}
            transition={{ duration: reduceMotion ? 0 : 0.2 }}
            role="status"
          >
            Coalescing: <strong>{mergeLabel}</strong>
          </motion.div>
        )}
      </AnimatePresence>

      <AnimatePresence>
        {moveLabel && (
          <motion.div
            key={`move-${moveLabel}`}
            className="move-label-pill"
            initial={reduceMotion ? false : { opacity: 0, x: 10 }}
            animate={{ opacity: 1, x: 0 }}
            exit={reduceMotion ? undefined : { opacity: 0, x: -10 }}
            transition={{ duration: reduceMotion ? 0 : 0.2 }}
            role="status"
          >
            {moveLabel}
          </motion.div>
        )}
      </AnimatePresence>

      <AnimatePresence>
        {failedRequest && (
          <motion.div
            key={`fail-${failedRequest.pid}-${failedRequest.size}-${failedRequest.reason}`}
            className="failed-request-pill"
            initial={reduceMotion ? false : { opacity: 0, y: -6 }}
            animate={
              reduceMotion
                ? { opacity: 1 }
                : { opacity: 1, y: 0, x: [0, -10, 10, -8, 8, -4, 4, 0] }
            }
            exit={reduceMotion ? undefined : { opacity: 0, y: -6 }}
            transition={{ duration: reduceMotion ? 0 : 0.5 }}
            role="alert"
          >
            Bounced Back: <strong>P{failedRequest.pid}</strong> ·{" "}
            <strong>{failedRequest.size} KB</strong> —{" "}
            {failedRequest.reason === "FRAGMENTED"
              ? `FRAGMENTED (free ${failedRequest.totalFree} KB, largest ${failedRequest.largest} KB)`
              : "INSUFFICIENT MEMORY"}
          </motion.div>
        )}
      </AnimatePresence>

      {banner && (
        <div className="sim-banner" role="status">
          {banner}
        </div>
      )}

      <div className="memory-bar" role="region" aria-label={title}>
        <AnimatePresence initial={false}>
          {blocks.map((b) => {
            const widthPct = Math.max((b.size / safeTotal) * 100, 4);
            const endAddr = b.start + b.size - 1;
            const fxClass = b.fx ? `block-fx-${b.fx}` : "";
            const isSelectable =
              Boolean(props.onSelectBlock) && b.state === "USED";
            const isSelected =
              b.state === "USED" &&
              props.selectedPid !== undefined &&
              props.selectedPid !== null &&
              b.pid === props.selectedPid;
            return (
              <motion.div
                key={b.id}
                layout={!reduceMotion}
                initial={reduceMotion ? false : { opacity: 0.4, scale: 0.96 }}
                animate={{ opacity: 1, scale: 1 }}
                exit={reduceMotion ? undefined : { opacity: 0, scale: 0.95 }}
                transition={{ duration: reduceMotion ? 0 : 0.25 }}
                className={`mem-block ${
                  b.state === "USED" ? "mem-used" : "mem-free"
                } ${fxClass} ${isSelectable ? "clickable" : ""} ${
                  isSelected ? "selected" : ""
                }`}
                style={{ flexGrow: b.size, flexBasis: `${widthPct}%` }}
                title={`Block #${b.id}: ${b.start}-${endAddr} (${b.size} KB)`}
                role={isSelectable ? "button" : undefined}
                tabIndex={isSelectable ? 0 : undefined}
                onClick={
                  isSelectable && props.onSelectBlock
                    ? () => props.onSelectBlock?.(b)
                    : undefined
                }
                onKeyDown={
                  isSelectable && props.onSelectBlock
                    ? (e) => {
                        if (e.key === "Enter" || e.key === " ") {
                          e.preventDefault();
                          props.onSelectBlock?.(b);
                        }
                      }
                    : undefined
                }
              >
                <span className="block-title">
                  {b.state === "USED" ? `P${b.pid}` : "FREE"}
                </span>
                <span className="block-size">{b.size} KB</span>
                <span className="block-range">
                  {b.start}–{endAddr}
                </span>
                {b.fx && (
                  <span className="block-fx-tag">{FX_LABELS[b.fx]}</span>
                )}
              </motion.div>
            );
          })}
        </AnimatePresence>
      </div>

      <div className="memory-axis">
        <span>0 KB</span>
        <span>{Math.floor(total / 2)} KB</span>
        <span>{total - 1} KB</span>
      </div>
    </div>
  );
}
