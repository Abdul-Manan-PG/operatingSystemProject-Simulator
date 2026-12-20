import type { ReactNode } from "react";
import { LESSONS } from "../../data/lessons";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { ViewId } from "../../types/simulator";

interface LayoutProps {
  explainPanel: ReactNode;
  mainVisual: ReactNode;
  statsPanel: ReactNode;
  eventLog: ReactNode;
  playbackControls: ReactNode;
}

const CONNECTION_LABELS = {
  mock: "MOCK MODE",
  connected: "LIVE CONNECTED",
  reconnecting: "RECONNECTING...",
  offline: "OFFLINE",
} as const;

export function Layout({
  explainPanel,
  mainVisual,
  statsPanel,
  eventLog,
  playbackControls,
}: LayoutProps) {
  const activeView = useSimulatorStore((s) => s.activeView);
  const setActiveView = useSimulatorStore((s) => s.setActiveView);
  const connectionStatus = useSimulatorStore((s) => s.connectionStatus);

  const navItems: { id: ViewId; label: string }[] = [
    ...LESSONS.map((l) => ({ id: l.id as ViewId, label: l.shortTitle })),
    { id: "sandbox", label: "Sandbox" },
    { id: "compare", label: "Compare" },
  ];

  return (
    <div className="app-shell">
      <header className="top-nav">
        <div className="brand">
          <span className="brand-title">MemSim</span>
          <span className="brand-sub">OS Memory &amp; Sync Simulator</span>
        </div>
        <nav className="nav-pills" aria-label="Lessons and modes">
          {navItems.map((item) => (
            <button
              key={item.id}
              type="button"
              className={`nav-pill ${activeView === item.id ? "active" : ""}`}
              onClick={() => setActiveView(item.id)}
            >
              {item.label}
            </button>
          ))}
        </nav>
        <span className={`conn-badge conn-${connectionStatus}`}>
          {CONNECTION_LABELS[connectionStatus]}
        </span>
      </header>

      <main className="workspace-grid">
        <aside className="panel panel-explain">{explainPanel}</aside>
        <section className="panel panel-main">{mainVisual}</section>
        <aside className="panel panel-side">
          {statsPanel}
          {eventLog}
        </aside>
      </main>

      <footer className="controls-bar">{playbackControls}</footer>
    </div>
  );
}
