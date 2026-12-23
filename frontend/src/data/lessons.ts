import type { LessonId, LessonMeta, MockLessonFile } from "../types/simulator";

import l1Data from "../../mocks/L1.events.json";
import l2Data from "../../mocks/L2.events.json";
import l3Data from "../../mocks/L3.events.json";
import l4Data from "../../mocks/L4.events.json";
import l5Data from "../../mocks/L5.events.json";
import l6Data from "../../mocks/L6.events.json";
import l7Data from "../../mocks/L7.events.json";
import l8Data from "../../mocks/L8.events.json";

export const LESSONS: LessonMeta[] = [
  {
    id: "L1",
    category: "Memory Management",
    title: "Memory Allocation & Splitting",
    shortTitle: "Memory Allocation",
    subtitle: "Contiguous block splitting",
    objective: "See how a contiguous memory pool is tracked and split on allocation.",
    predictPrompt:
      "When P101 asks for 200 KB from a 1000 KB free block, how many blocks remain and what are their address ranges?",
    takeaway:
      "A chosen free block is split into the allocated partition and a leftover free hole; exact fits leave no zero-size remainder.",
    scenarios: "S-01, S-11",
  },
  {
    id: "L2",
    category: "Memory Management",
    title: "Fit Policies: First, Best & Worst Fit",
    shortTitle: "Fit Policies",
    subtitle: "First, Best & Worst Fit",
    objective: "Compare where the same 212 KB request lands under First, Best, and Worst Fit.",
    predictPrompt:
      "In the 1930 KB pool (holes 100, 500, 200, 300, 600), which hole does First Fit pick for P5 (212 KB)?",
    takeaway:
      "Each policy trades scan work against the size of the leftover fragment.",
    scenarios: "S-02",
  },
  {
    id: "L3",
    category: "Memory Management",
    title: "Deallocation & Coalescing",
    shortTitle: "Coalescing",
    subtitle: "Merging adjacent free holes",
    objective: "Watch freed partitions merge automatically with free neighbours on either or both sides.",
    predictPrompt:
      "If P1, P2, and P3 sit side-by-side and we terminate P2, then P1, then P3, at which step does coalescing merge both sides?",
    takeaway:
      "Coalescing prevents tiny unusable holes from piling up between adjacent free regions.",
    scenarios: "S-04",
  },
  {
    id: "L4",
    category: "Memory Management",
    title: "External Fragmentation",
    shortTitle: "Fragmentation",
    subtitle: "External fragmentation limits",
    objective: "Understand why 600 KB of total free memory can still reject a 300 KB request.",
    predictPrompt:
      "With four 150 KB holes (600 KB total free), will a 300 KB request succeed or fail, and what is the fragmentation %?",
    takeaway:
      "External fragmentation is 1 - (largestFree / totalFree). When no single hole fits, allocation fails as FRAGMENTED.",
    scenarios: "S-03",
  },
  {
    id: "L5",
    category: "Memory Management",
    title: "Memory Compaction",
    shortTitle: "Compaction",
    subtitle: "Relocating blocks to 0% frag",
    objective: "Consolidate scattered free holes by relocating used blocks to low addresses.",
    predictPrompt:
      "In the 600 KB pool with P1 (0-99), P2 (150-229), and P3 (300-359), how many blocks must move?",
    takeaway:
      "Compaction eliminates external fragmentation (0%) at the cost of relocating used blocks under exclusive lock.",
    scenarios: "S-05, S-06, S-09",
  },
  {
    id: "L6",
    category: "Concurrency & Sync",
    title: "Simulating Processes & Bounded Queue",
    shortTitle: "Simulating Processes",
    subtitle: "Bounded queue & semaphores",
    objective: "Observe how counting semaphores (empty, full) coordinate producers and the allocator consumer.",
    predictPrompt:
      "With queue capacity 3, what happens when the 4th producer thread tries to enqueue a request?",
    takeaway:
      "Counting semaphores track available slots and items, putting threads to sleep instead of busy-looping.",
    scenarios: "S-07, S-10",
  },
  {
    id: "L7",
    category: "Concurrency & Sync",
    title: "Mutex Locks & Race Conditions",
    shortTitle: "Mutex Locks & Races",
    subtitle: "Safe locking vs race demo",
    objective: "Contrast safe mutual exclusion against an unguarded race condition.",
    predictPrompt:
      "When two threads check the same free hole without a mutex, what invariant breaks?",
    takeaway:
      "The pool mutex serializes the critical section so no two threads claim the same memory region.",
    scenarios: "S-08",
  },
  {
    id: "L8",
    category: "Lab & Benchmarks",
    title: "Full Walkthrough Demo",
    shortTitle: "Full Walkthrough",
    subtitle: "Guided 9-step lab demo",
    objective: "Walk through allocation, synchronization, freeing, compaction, and policy benchmarking together.",
    predictPrompt:
      "After allocating P101 and P102, freeing P101, and compacting, what address does P102 move to?",
    takeaway:
      "All modules communicate through the shared contract and emit ordered events for truthful playback.",
    scenarios: "S-15",
  },
];

export const MOCK_LESSONS: Record<LessonId, MockLessonFile> = {
  L1: l1Data as MockLessonFile,
  L2: l2Data as MockLessonFile,
  L3: l3Data as MockLessonFile,
  L4: l4Data as MockLessonFile,
  L5: l5Data as MockLessonFile,
  L6: l6Data as MockLessonFile,
  L7: l7Data as MockLessonFile,
  L8: l8Data as MockLessonFile,
};

export const LESSON_MAP: Record<LessonId, LessonMeta> = LESSONS.reduce(
  (acc, item) => {
    acc[item.id] = item;
    return acc;
  },
  {} as Record<LessonId, LessonMeta>,
);
