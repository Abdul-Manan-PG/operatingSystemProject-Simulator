# setup.md: Environment Setup

Memory Allocation & Synchronization Simulator  
OS Lab Semester Project, UET Lahore (New Campus)

This guide explains how to set up and run the **backend** and **frontend** on:

1. **Ubuntu / Linux** (native or VM) — full live backend + frontend + tests/sanitizers
2. **Windows with WSL2** — full live backend + frontend + tests/sanitizers
3. **Native Windows** (no WSL2) — frontend mock mode only

---

## 1. Prerequisites & Platform Support Matrix

| Platform | Backend (C11 / pthreads / semaphores) | Frontend (Live mode) | Frontend (Mock mode) | Valgrind / ASan / TSan |
|---|---|---|---|---|
| **Ubuntu / Linux (22.04 / 24.04)** | Yes | Yes | Yes | Yes |
| **Windows + WSL2 (Ubuntu)** | Yes (inside WSL2) | Yes (WSL2 or Windows) | Yes | Yes (inside WSL2) |
| **Native Windows (PowerShell / CMD)** | No | Only if backend runs in WSL2/VM | Yes | No |

### Required Tools

| Tool | Version | Purpose |
|---|---|---|
| Ubuntu Linux | 22.04 or 24.04 (native, VM, or WSL2) | Target platform (POSIX threads and semaphores) |
| `gcc` | 11+ | C11 compiler |
| `make` | any | Build automation |
| `gdb` | any | Debugging |
| `valgrind` | 3.18+ | Leak check and Helgrind (race detection) |
| Node.js | 20 LTS or newer | Frontend toolchain |
| `npm` | 10+ | Frontend package manager |
| `git` | any | Version control |
| `curl` / `jq` | any | Testing API endpoints |

> Plain Windows and macOS cannot run the C backend natively because the project relies on Linux POSIX `pthreads` and `sem_init` semantics. On Windows, use **WSL2** (recommended) to run the real backend.

---

## 2. Ubuntu / Linux Setup

### 2.1 Install system packages

```bash
sudo apt update
sudo apt install -y build-essential gdb valgrind git curl jq
```

### 2.2 Install Node.js 20 LTS (via nvm)

```bash
curl -o- https://raw.githubusercontent.com/nvm-sh/nvm/v0.39.7/install.sh | bash
source ~/.bashrc
nvm install 20
node -v && npm -v
```

Optional (only if building an ncurses TUI fallback later):

```bash
sudo apt install -y libncurses-dev
```

### 2.3 Clone or pull the repository

First time:

```bash
git clone https://github.com/Abdul-Manan-PG/operatingSystemProject-Simulator.git memsim
cd memsim
```

Updating an existing clone:

```bash
cd memsim
git pull origin main
```

---

## 3. Running on Ubuntu / Linux

### 3.1 Backend (HTTP + WebSocket server)

```bash
cd backend
make
./memsim --port 8080 --pool 1000 --policy first
```

Command-line flags:

| Flag | Default | Meaning |
|---|---|---|
| `--port` | `8080` | HTTP and WebSocket port |
| `--pool` | `1000` | Initial memory pool size in KB |
| `--policy` | `first` | `first`, `best`, or `worst` |
| `--seed` | `42` | Random seed for workload generator |
| `--cli` | off | Run the terminal menu instead of the API server |
| `--help` | off | Print usage and exit |

CLI fallback mode (no browser needed):

```bash
cd backend
./memsim --cli --pool 1000 --policy first
```

Smoke test (in another terminal while the server is running):

```bash
curl -s http://localhost:8080/api/snapshot | jq .
```

Expected: one free block spanning `0` to `pool - 1` (e.g. `0` to `999`).

### 3.2 Frontend (Live mode — connects to C backend)

```bash
cd frontend
npm install
npm run dev
```

Open **`http://localhost:5173`**. When the backend is running on port `8080`, the top-right badge displays **`LIVE CONNECTED`**.

### 3.3 Frontend (Mock mode — no backend required)

The frontend can replay scripted/recorded lesson files from `frontend/mocks/` (`L1.events.json` – `L8.events.json`):

```bash
cd frontend
npm install
VITE_USE_MOCK=true npm run dev
```

Open **`http://localhost:5173`**. The badge displays **`MOCK MODE`**.

### 3.4 Running both together (two terminals)

**Terminal 1 (backend):**

```bash
cd backend && make && ./memsim --port 8080 --pool 1000 --policy first
```

**Terminal 2 (frontend):**

```bash
cd frontend && npm run dev
```

Open **`http://localhost:5173`** in Chrome or Firefox.

---

## 4. Running on Windows

### Option A — Windows + WSL2 (Recommended: full live backend + frontend)

1. **Install WSL2 with Ubuntu** (run once in PowerShell as Administrator, then restart if prompted):

   ```powershell
   wsl --install
   ```

2. **Inside the WSL2 Ubuntu terminal**, install the Linux packages and Node.js 20 (same steps as [Section 2](#2-ubuntu--linux-setup)):

   ```bash
   sudo apt update
   sudo apt install -y build-essential gdb valgrind git curl jq
   ```

3. **Build, test, and start the backend inside WSL2:**

   If the repo is on your Windows `E:` drive, WSL2 mounts it under `/mnt/e/`:

   ```bash
   cd "/mnt/e/University/Semester 5/OS-Lab/operatingSystemProject-Simulator/backend"
   make
   make test
   ./memsim --port 8080 --pool 1000 --policy first
   ```

   *(Tip: for faster builds, you can also clone the repo directly inside your WSL2 home directory, e.g. `~/memsim`.)*

4. **Start the frontend** (either in a second WSL2 terminal using `npm run dev`, or in Windows PowerShell):

   ```powershell
   cd "E:\University\Semester 5\OS-Lab\operatingSystemProject-Simulator\frontend"
   npm.cmd install
   npm.cmd run dev
   ```

   WSL2 forwards `localhost:8080` to Windows automatically, so Vite's proxy connects straight to the WSL2 backend.

5. Open **`http://localhost:5173`** in your Windows browser (badge should show **`LIVE CONNECTED`**).

### Option B — Native Windows (Frontend Mock Mode only, no WSL2)

If you do not have WSL2 installed, you can still run and inspect all lesson animations in mock mode using **Node.js 20+** and **Git for Windows**.

**Windows PowerShell:**

```powershell
cd frontend
npm.cmd install
$env:VITE_USE_MOCK="true"; npm.cmd run dev
```

> Why `npm.cmd`? On systems where PowerShell blocks script execution (`PSSecurityException` on `npm.ps1`), `npm.cmd` runs npm safely without changing system execution policy.

**Command Prompt (CMD):**

```cmd
cd frontend
npm install
set VITE_USE_MOCK=true && npm run dev
```

Open **`http://localhost:5173`** (badge shows **`MOCK MODE`**).

> To switch back to live mode in the same PowerShell session later, clear the env var with:
> `Remove-Item Env:VITE_USE_MOCK -ErrorAction SilentlyContinue`

---

## 5. Repository Layout, Vendored Libraries & Config Reference

### 5.1 Repository layout

```text
memsim/
├── .github/workflows/ci.yml      # Ubuntu CI (gcc, tests, ASan, TSan, Valgrind, lint, build)
├── backend/
│   ├── include/memsim.h          # Frozen shared contract (structs, enums, public API)
│   ├── src/                      # One .c file per module
│   ├── vendor/                   # Pinned mongoose.c/.h, cJSON.c/.h, VERSIONS.txt
│   ├── tests/                    # Automated C tests (test_foundation.c, test_alloc.c)
│   ├── main.c                    # Entry point (CLI flags, wiring, clean shutdown)
│   └── Makefile
├── frontend/
│   ├── mocks/                    # L1–L8 mock event files (animation.md §9)
│   ├── src/                      # Types, Zustand store, EventPlayer, shared UI, lessons
│   ├── .env.example
│   └── vite.config.ts            # Dev proxy for /api and /ws
├── docs/                         # Project specification & planning docs
├── .gitignore
└── README.md
```

### 5.2 Vendored C libraries (`backend/vendor/`)

Both single-file C libraries are **already committed** in `backend/vendor/` with versions, URLs, licenses, and SHA-256 hashes recorded in `backend/vendor/VERSIONS.txt`:

- **Mongoose** `7.24` (`mongoose.c`, `mongoose.h`)
- **cJSON** `v1.7.19` (`cJSON.c`, `cJSON.h`)

No manual download is needed when cloning the repository.

### 5.3 Backend Makefile (`backend/Makefile`)

Project source files compile under strict C11 with `-Wall -Wextra -Wpedantic`, while vendored third-party libraries compile with `-std=gnu11 -D_GNU_SOURCE` so glibc exposes `struct ip_mreq` and `alloca()` needed by Mongoose on Linux:

```make
CC            = gcc
CFLAGS        = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -pthread -Iinclude -Ivendor
VENDOR_CFLAGS = -std=gnu11 -D_GNU_SOURCE -g -pthread -Ivendor
LDFLAGS       = -pthread

APP_SRC    = $(wildcard src/*.c) main.c
VENDOR_SRC = vendor/mongoose.c vendor/cJSON.c
APP_OBJ    = $(APP_SRC:.c=.o)
VENDOR_OBJ = $(VENDOR_SRC:.c=.o)

all: memsim

memsim: $(APP_OBJ) $(VENDOR_OBJ)
	$(CC) $(APP_OBJ) $(VENDOR_OBJ) -o $@ $(LDFLAGS)

src/%.o: src/%.c include/memsim.h
	$(CC) $(CFLAGS) -c $< -o $@

main.o: main.c include/memsim.h
	$(CC) $(CFLAGS) -c $< -o $@

vendor/%.o: vendor/%.c
	$(CC) $(VENDOR_CFLAGS) -c $< -o $@

tsan:
	$(CC) $(VENDOR_CFLAGS) -fsanitize=thread $(APP_SRC) $(VENDOR_SRC) -Iinclude -o memsim_tsan $(LDFLAGS)

asan:
	$(CC) $(VENDOR_CFLAGS) -fsanitize=address,undefined $(APP_SRC) $(VENDOR_SRC) -Iinclude -o memsim_asan $(LDFLAGS)

test:
	$(MAKE) -C tests run

clean:
	rm -f $(APP_OBJ) $(VENDOR_OBJ) memsim memsim_tsan memsim_asan
	$(MAKE) -C tests clean

.PHONY: all tsan asan test clean
```

### 5.4 Frontend Vite dev proxy (`frontend/vite.config.ts`)

Avoids CORS issues in development by proxying `/api` and `/ws` to the backend on port `8080`:

```ts
import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

export default defineConfig({
  plugins: [react()],
  server: {
    proxy: {
      "/api": "http://localhost:8080",
      "/ws": { target: "ws://localhost:8080", ws: true },
    },
  },
});
```

---

## 6. Quality Tooling & Verification

All backend quality checks run on Ubuntu / Linux or WSL2. Frontend checks run on Linux, WSL2, or native Windows (use `npm.cmd` on PowerShell if needed).

| Check | Command | Must be clean before merge |
|---|---|---|
| Compile warnings | `cd backend && make` | Zero warnings in project files |
| Unit tests | `cd backend && make test` | All tests pass (`test_foundation`, `test_alloc`) |
| Memory leaks (foundation) | `cd backend && valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 ./tests/test_foundation` | Zero leaks |
| Memory leaks (allocation) | `cd backend && valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1 ./tests/test_alloc` | Zero leaks |
| Data races (Helgrind) | `cd backend && valgrind --tool=helgrind ./memsim --cli` | Zero races in safe mode |
| Data races (TSan) | `cd backend && make tsan && ./memsim_tsan` | Zero reports in safe mode |
| Memory errors (ASan/UBSan) | `cd backend && make asan && ./memsim_asan` | Zero reports |
| Frontend lint | `cd frontend && npm run lint` | 0 warnings, 0 errors |
| Frontend types & build | `cd frontend && npm run build` | No TypeScript or Vite errors |

> Do not run TSan or Helgrind on the deliberate **unsafe mode** (lesson L7). That mode races on purpose.

Every push to `main` and `feature/**` also runs these checks automatically on Ubuntu in GitHub Actions (`.github/workflows/ci.yml`).

---

## 7. Troubleshooting

| Problem | Fix |
|---|---|
| `npm.ps1 cannot be loaded because running scripts is disabled` (Windows PowerShell) | Use `npm.cmd` and `npx.cmd` instead of `npm` / `npx` |
| `VITE_USE_MOCK=true npm run dev` fails in PowerShell | PowerShell uses `$env:VITE_USE_MOCK="true"; npm.cmd run dev` (CMD uses `set VITE_USE_MOCK=true && npm run dev`) |
| `storage size of 'mreq' isn't known` or implicit `alloca` in `mongoose.c` | Ensure `VENDOR_CFLAGS` in `backend/Makefile` uses `-std=gnu11 -D_GNU_SOURCE` |
| `undefined reference to sem_init` or `pthread_*` | Add `-pthread` to both `CFLAGS` and `LDFLAGS` |
| Port `8080` already in use | Linux/WSL2: `lsof -i :8080` and kill the process, or start with `--port 8081` and update `frontend/vite.config.ts` |
| Browser shows CORS errors | Call relative paths (`/api/...`), not `http://localhost:8080/api/...`, so requests pass through the Vite proxy |
| WebSocket closes immediately / stays `RECONNECTING...` | Confirm the backend is running on port `8080` and `vite.config.ts` has `ws: true` |
| Valgrind reports "still reachable" | Ensure shutdown joins all threads and frees the pool, queue, process table, and event bus |
| Animation out of sync with memory map | Check snapshot resync logic in `docs/animation.md` section 7 |
| Deadlock on exit | Verify the `REQ_STOP` poison-pill request is sent and every blocked thread is woken (`docs/rules.md` R-C16) |

---

## 8. Git Workflow Quick Start

```bash
git checkout -b feature/F2-coalescing
# work, commit small and often
git push -u origin feature/F2-coalescing
# verify GitHub Actions CI passes, then merge into main (see docs/rules.md section 6)
```
