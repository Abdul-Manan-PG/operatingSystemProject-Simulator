import type { ReactNode } from "react";
import { LESSONS } from "../../data/lessons";
import { useSimulatorStore } from "../../store/useSimulatorStore";
import type { LessonCategory, ViewId } from "../../types/simulator";

interface SidebarNavProps {
  collapsed: boolean;
  mobileOpen: boolean;
  onCloseMobile: () => void;
}

interface NavEntry {
  id: ViewId;
  category: LessonCategory;
  label: string;
  subtitle: string;
}

const NAV_ENTRIES: NavEntry[] = [
  ...LESSONS.filter((l) => l.category === "Memory Management").map((l) => ({
    id: l.id as ViewId,
    category: l.category,
    label: l.shortTitle,
    subtitle: l.subtitle,
  })),
  ...LESSONS.filter((l) => l.category === "Concurrency & Sync").map((l) => ({
    id: l.id as ViewId,
    category: l.category,
    label: l.shortTitle,
    subtitle: l.subtitle,
  })),
  {
    id: "sandbox",
    category: "Lab & Benchmarks",
    label: "Sandbox",
    subtitle: "Free-form interactive mode",
  },
  {
    id: "compare",
    category: "Lab & Benchmarks",
    label: "Policy Benchmark",
    subtitle: "Seeded charts & CSV export",
  },
  ...LESSONS.filter((l) => l.category === "Lab & Benchmarks").map((l) => ({
    id: l.id as ViewId,
    category: l.category,
    label: l.shortTitle,
    subtitle: l.subtitle,
  })),
];

const CATEGORIES: LessonCategory[] = [
  "Memory Management",
  "Concurrency & Sync",
  "Lab & Benchmarks",
];

function NavIcon({ id }: { id: ViewId }): ReactNode {
  switch (id) {
    case "L1":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <rect x="1.5" y="4" width="13" height="8" rx="1.5" />
          <line x1="6.5" y1="4" x2="6.5" y2="12" />
        </svg>
      );
    case "L2":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <rect x="1.5" y="2.5" width="13" height="3" rx="1" />
          <rect x="1.5" y="6.5" width="9" height="3" rx="1" />
          <rect x="1.5" y="10.5" width="11" height="3" rx="1" />
        </svg>
      );
    case "L3":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <path d="M2 8h4M10 8h4M5 5.5L7.5 8 5 10.5M11 5.5L8.5 8 11 10.5" />
        </svg>
      );
    case "L4":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <rect x="1.5" y="4" width="3" height="8" rx="0.8" />
          <rect x="6.5" y="4" width="3" height="8" rx="0.8" strokeDasharray="1.5 1.5" />
          <rect x="11.5" y="4" width="3" height="8" rx="0.8" />
        </svg>
      );
    case "L5":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <rect x="1.5" y="4" width="5.5" height="8" rx="1" />
          <path d="M13.5 8H9M11 5.5L8.5 8 11 10.5" />
        </svg>
      );
    case "L6":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <rect x="2" y="3" width="12" height="4" rx="1" />
          <rect x="2" y="9" width="12" height="4" rx="1" />
          <circle cx="5" cy="5" r="0.8" fill="currentColor" />
          <circle cx="8" cy="5" r="0.8" fill="currentColor" />
        </svg>
      );
    case "L7":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <rect x="3" y="7" width="10" height="7" rx="1.5" />
          <path d="M5.5 7V5a2.5 2.5 0 015 0v2" />
        </svg>
      );
    case "sandbox":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <path d="M3 13l3-3M9.5 3.5l3 3L6 13H3v-3l6.5-6.5z" />
        </svg>
      );
    case "compare":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <line x1="3" y1="13" x2="3" y2="8" />
          <line x1="8" y1="13" x2="8" y2="4" />
          <line x1="13" y1="13" x2="13" y2="6" />
        </svg>
      );
    case "L8":
      return (
        <svg viewBox="0 0 16 16" width="16" height="16" fill="none" stroke="currentColor" strokeWidth="1.5" aria-hidden="true">
          <polygon points="4,3 13,8 4,13" />
        </svg>
      );
  }
}

export function SidebarNav({
  collapsed,
  mobileOpen,
  onCloseMobile,
}: SidebarNavProps) {
  const activeView = useSimulatorStore((s) => s.activeView);
  const setActiveView = useSimulatorStore((s) => s.setActiveView);

  const handleSelect = (id: ViewId) => {
    setActiveView(id);
    onCloseMobile();
  };

  return (
    <>
      {mobileOpen && (
        <div
          className="sidebar-backdrop"
          onClick={onCloseMobile}
          aria-hidden="true"
        />
      )}
      <aside
        className={`sidebar-nav ${collapsed ? "collapsed" : ""} ${
          mobileOpen ? "mobile-open" : ""
        }`}
        aria-label="Simulator modules"
      >
        {CATEGORIES.map((category) => {
          const items = NAV_ENTRIES.filter((e) => e.category === category);
          return (
            <div key={category} className="sidebar-group">
              {!collapsed && (
                <div className="sidebar-group-title">{category}</div>
              )}
              <div className="sidebar-items">
                {items.map((item) => {
                  const isActive = activeView === item.id;
                  return (
                    <button
                      key={item.id}
                      type="button"
                      title={
                        collapsed
                          ? `${item.label} — ${item.subtitle}`
                          : undefined
                      }
                      aria-current={isActive ? "page" : undefined}
                      className={`sidebar-item ${isActive ? "active" : ""}`}
                      onClick={() => handleSelect(item.id)}
                    >
                      <span className="sidebar-item-icon">
                        <NavIcon id={item.id} />
                      </span>
                      {!collapsed && (
                        <span className="sidebar-item-text">
                          <span className="sidebar-item-label">
                            {item.label}
                          </span>
                          <span className="sidebar-item-sub">
                            {item.subtitle}
                          </span>
                        </span>
                      )}
                    </button>
                  );
                })}
              </div>
            </div>
          );
        })}
      </aside>
    </>
  );
}
