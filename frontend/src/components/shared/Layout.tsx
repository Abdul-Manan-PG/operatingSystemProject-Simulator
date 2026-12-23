import { useState, type ReactNode } from "react";
import { LESSON_MAP } from "../../data/lessons";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { LessonId, ViewId } from "../../types/simulator";
import { SidebarNav } from "./SidebarNav";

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

function getBreadcrumb(view: ViewId): { category: string; label: string } {
  if (view === "sandbox") {
    return { category: "Lab & Benchmarks", label: "Sandbox" };
  }
  if (view === "compare") {
    return { category: "Lab & Benchmarks", label: "Policy Benchmark" };
  }
  const meta = LESSON_MAP[view as LessonId];
  return { category: meta.category, label: meta.shortTitle };
}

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

  const [sidebarCollapsed, setSidebarCollapsed] = useState(false);
  const [mobileMenuOpen, setMobileMenuOpen] = useState(false);

  const breadcrumb = getBreadcrumb(activeView);

  return (
    <div className="app-shell">
      <header className="top-nav">
        <div className="top-nav-left">
          <button
            type="button"
            className="sidebar-toggle-btn desktop-only"
            aria-label={sidebarCollapsed ? "Expand menu" : "Collapse menu"}
            aria-expanded={!sidebarCollapsed}
            onClick={() => setSidebarCollapsed((prev) => !prev)}
            title={sidebarCollapsed ? "Expand menu" : "Collapse menu"}
          >
            <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.6" aria-hidden="true">
              <line x1="2" y1="4" x2="14" y2="4" />
              <line x1="2" y1="8" x2="14" y2="8" />
              <line x1="2" y1="12" x2="14" y2="12" />
            </svg>
          </button>
          <button
            type="button"
            className="sidebar-toggle-btn mobile-only"
            aria-label="Open navigation menu"
            aria-expanded={mobileMenuOpen}
            onClick={() => setMobileMenuOpen((prev) => !prev)}
          >
            <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.6" aria-hidden="true">
              <line x1="2" y1="4" x2="14" y2="4" />
              <line x1="2" y1="8" x2="14" y2="8" />
              <line x1="2" y1="12" x2="14" y2="12" />
            </svg>
          </button>

          <div className="brand">
            <span className="brand-title">MemSim</span>
            <span className="brand-sub">OS Memory &amp; Sync</span>
          </div>
        </div>

        <div className="top-breadcrumb" aria-label="Current module">
          <span className="breadcrumb-cat">{breadcrumb.category}</span>
          <span className="breadcrumb-sep" aria-hidden="true">
            /
          </span>
          <span className="breadcrumb-curr">{breadcrumb.label}</span>
        </div>

        <div className="top-nav-right">
          {activeView !== "L8" && (
            <button
              type="button"
              className="ctrl-btn quick-demo-btn"
              onClick={() => setActiveView("L8")}
            >
              Full Walkthrough
            </button>
          )}
          <span className={`conn-badge conn-${connectionStatus}`}>
            <span className="conn-dot" aria-hidden="true" />
            {CONNECTION_LABELS[connectionStatus]}
          </span>
        </div>
      </header>

      <div className={`app-body ${sidebarCollapsed ? "sidebar-is-collapsed" : ""}`}>
        <SidebarNav
          collapsed={sidebarCollapsed}
          mobileOpen={mobileMenuOpen}
          onCloseMobile={() => setMobileMenuOpen(false)}
        />

        <main className="workspace-grid">
          <aside className="panel panel-explain">{explainPanel}</aside>
          <section className="panel panel-main">{mainVisual}</section>
          <aside className="panel panel-side">
            {statsPanel}
            {eventLog}
          </aside>
        </main>
      </div>

      <footer className="controls-bar">{playbackControls}</footer>
    </div>
  );
}
