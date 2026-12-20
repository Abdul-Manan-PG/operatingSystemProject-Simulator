import { useSimulatorStore } from "../store/useSimulatorStore";
import { ComparePage } from "./ComparePage";
import { L1Lesson } from "./L1Lesson";
import { L2Lesson } from "./L2Lesson";
import { L3Lesson } from "./L3Lesson";
import { L4Lesson } from "./L4Lesson";
import { L5Lesson } from "./L5Lesson";
import { L6Lesson } from "./L6Lesson";
import { L7Lesson } from "./L7Lesson";
import { L8Lesson } from "./L8Lesson";
import { SandboxPage } from "./SandboxPage";

export function LessonView() {
  const activeView = useSimulatorStore((s) => s.activeView);

  if (activeView === "L1") return <L1Lesson />;
  if (activeView === "L2") return <L2Lesson />;
  if (activeView === "L3") return <L3Lesson />;
  if (activeView === "L4") return <L4Lesson />;
  if (activeView === "L5") return <L5Lesson />;
  if (activeView === "L6") return <L6Lesson />;
  if (activeView === "L7") return <L7Lesson />;
  if (activeView === "L8") return <L8Lesson />;
  if (activeView === "compare") return <ComparePage />;
  return <SandboxPage />;
}
