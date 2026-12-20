# Memory Allocation & Synchronization Simulator

An **Operating Systems Lab** semester project at the Department of Computer Science, **UET Lahore (New Campus)**, submitted to **Mr. Waleed Tariq**.

The simulator models how an operating system allocates, tracks, and reclaims contiguous main memory across competing processes using POSIX threads, mutex locks, and counting semaphores. Every backend action emits real-time events played back as step-by-step animations in a React web interface.

> **Current state:** Phase 0 (Foundation) — frozen contracts, vendored C libraries, buildable skeleton, mock event fixtures, and CI workflow. Feature modules F1–F7 are ready to be implemented on dedicated feature branches.

## Team & Module Ownership

| Member | Roll No. | Backend Modules | Lessons / Tests |
|---|---|---|---|
| **Abdul Hanan** | 2024-CS-642 | `memory.c`, `alloc.c` (pool init, partitions, First/Best/Worst Fit) | L1, L2 UI, allocation tests |
| **Ali Hussnain** | 2024-CS-636 | `queue.c`, `threads.c` (pthreads, mutex, semaphores, producer-consumer) | L6, L7 UI, concurrency tests |
| **Saif ur Rehman** | 2024-CS-642* | `free.c` (deallocation, coalescing, compaction) | L3, L5 UI, reclamation tests |
| **Abdul Manan** | 2024-CS-643 | `process.c`, `stats.c`, `api.c`, `events.c` | Frontend shell, `EventPlayer`, L4, L8, Compare, integration tests |

\* Duplicate roll number noted in [PRD.md](docs/PRD.md#12-open-items-to-resolve) — confirm and update before final submission.

## Architecture

- **Backend (`backend/`)**: C11 (`gcc`, `-pthread`, POSIX semaphores) with vendored [Mongoose 7.24](backend/vendor/VERSIONS.txt) (HTTP/WebSocket) and [cJSON v1.7.19](backend/vendor/VERSIONS.txt) (JSON).
- **Frontend (`frontend/`)**: React + Vite + TypeScript (strict mode), Framer Motion, Recharts, and Zustand.
- **Data Flow**: UI sends REST commands (`/api/*`) → backend executes via bounded producer-consumer queue and allocator worker → emits ordered events over WebSocket (`/ws`) → frontend `EventPlayer` animates each event and resyncs via `GET /api/snapshot`.
- **Fallback Interface**: Terminal CLI menu (`./memsim --cli`).

## Repository Layout

```text
.
├── .github/workflows/ci.yml      # Ubuntu CI: gcc, tests, ASan, TSan, Valgrind, lint & build
├── backend/
│   ├── include/memsim.h          # Frozen shared contract (structs, enums, API)
│   ├── src/                      # One .c file per module
│   ├── vendor/                   # Pinned mongoose.c/.h, cJSON.c/.h, VERSIONS.txt
│   ├── tests/                    # Automated C test suite (test_foundation.c)
│   ├── main.c                    # Entry point (CLI flags, wiring, clean shutdown)
│   └── Makefile
├── frontend/
│   ├── mocks/                    # L1–L8 mock event files (animation.md §9)
│   ├── src/                      # Types, Zustand store, EventPlayer, shared UI, LessonView
│   ├── .env.example
│   └── vite.config.ts            # Dev proxy for /api and /ws
├── docs/                         # Project documentation (PRD, context, plan, rules, etc.)
├── .gitignore
└── README.md
```

## Quick Start

### Backend (Ubuntu 22.04/24.04 or WSL2)

```bash
cd backend
make
./memsim --port 8080 --pool 1000 --policy first
```

CLI fallback mode:

```bash
cd backend
./memsim --cli --pool 1000 --policy first
```

Verify the server:

```bash
curl -s http://localhost:8080/api/snapshot | jq .
```

Quality checks:

```bash
cd backend
make test
make asan && ./memsim_asan
make tsan && ./memsim_tsan
valgrind --leak-check=full ./tests/test_foundation
```

### Frontend (Live mode — requires running backend)

```bash
cd frontend
npm install
npm run dev
# Open http://localhost:5173
```

### Frontend (Mock mode — no backend required)

```bash
cd frontend
npm install
VITE_USE_MOCK=true npm run dev
```

On Windows PowerShell:

```powershell
cd frontend
npm.cmd install
$env:VITE_USE_MOCK="true"; npm.cmd run dev
```

## Documentation

| Document | Contents |
|---|---|
| [docs/context.md](docs/context.md) | Architecture, frozen C structs, REST & snapshot contract |
| [docs/PRD.md](docs/PRD.md) | Goals, functional & non-functional requirements, acceptance criteria |
| [docs/scenario.md](docs/scenario.md) | Functional & acceptance scenarios (S-01 to S-15) |
| [docs/animation.md](docs/animation.md) | Event catalogue, lessons L1–L8, animation rules & mock format |
| [docs/rules.md](docs/rules.md) | Coding, concurrency, API, frontend, git, testing rules & Definition of Done |
| [docs/plan.md](docs/plan.md) | Phase-by-phase delivery plan and status tracker |
| [docs/setup.md](docs/setup.md) | Environment setup and troubleshooting guide |

## Git & PR Workflow

1. Create a feature branch from `main`:
   ```bash
   git checkout -b feature/F1-allocation
   ```
2. Keep commits small and descriptive (e.g. `alloc: add best-fit with deterministic tie-break`).
3. Ensure all CI checks and the Definition of Done in [docs/rules.md](docs/rules.md#8-definition-of-done-per-feature) pass before opening a pull request.
4. Every PR must be reviewed by another team member before merging into `main`.
