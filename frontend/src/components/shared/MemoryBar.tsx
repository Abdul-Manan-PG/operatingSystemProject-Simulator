import { AnimatePresence, motion } from "framer-motion";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { BlockFx, RequestToken, VBlock } from "../../types/simulator";

const FX_LABELS: Record<BlockFx, string> = {
  "scan-ok": "fits",
  "scan-no": "too small",
  chosen: "chosen",
  moving: "moving",
  race: "RACE!",
};

interface MemoryBarProps {
  title?: string;
  total?: number;
  blocks?: VBlock[];
  banner?: string | null;
  requestToken?: RequestToken | null;
  compact?: boolean;
}

export function MemoryBar(props: MemoryBarProps) {
  const storeTotal = useSimulatorStore((s) => s.visual.total);
  const storeBlocks = useSimulatorStore((s) => s.visual.blocks);
  const storeBanner = useSimulatorStore((s) => s.visual.banner);
  const storeToken = useSimulatorStore((s) => s.requestToken);
  const reduceMotion = useSimulatorStore((s) => s.reduceMotion);

  const total = props.total ?? storeTotal;
  const blocks = props.blocks ?? storeBlocks;
  const banner = props.banner !== undefined ? props.banner : storeBanner;
  const requestToken =
    props.requestToken !== undefined ? props.requestToken : storeToken;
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
                } ${fxClass}`}
                style={{ flexGrow: b.size, flexBasis: `${widthPct}%` }}
                title={`Block #${b.id}: ${b.start}-${endAddr} (${b.size} KB)`}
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
