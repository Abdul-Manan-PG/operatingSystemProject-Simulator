# setup.md: Environment Setup

Memory Allocation & Synchronization Simulator
OS Lab Semester Project, UET Lahore (New Campus)

This file gets every team member from a fresh Ubuntu machine to a running backend and frontend.

---

## 1. Prerequisites

| Tool | Version | Purpose |
|---|---|---|
| Ubuntu Linux | 22.04 or 24.04 (VM, WSL2 or native) | Target platform (POSIX threads and semaphores) |
| gcc | 11+ | C11 compiler |
| make | any | Build |
| gdb | any | Debugging |
| valgrind | 3.18+ | Leak check and Helgrind (race detection) |
| Node.js | 20 LTS or newer | Frontend toolchain |
| npm | 10+ | Package manager |
| git | any | Version control |
| curl | any | Testing API endpoints |

> WSL2 works fine. Plain Windows or macOS does not (no `sem_init` on macOS, no pthreads semantics we rely on in Windows).

## 2. Install system packages

```bash
sudo apt update
sudo apt install -y build-essential gdb valgrind git curl jq
```

Install Node.js 20 (via nvm):

```bash
curl -o- https://raw.githubusercontent.com/nvm-sh/nvm/v0.39.7/install.sh | bash
source ~/.bashrc
nvm install 20
node -v && npm -v
```

Optional (only if the team builds the ncurses TUI fallback):

```bash
sudo apt install -y libncurses-dev
```

## 3. Get the code

```bash
git clone <repo-url> memsim
cd memsim
```

Expected layout:

```
memsim/
├── backend/
│   ├── include/memsim.h          # shared contract (structs + API)
│   ├── src/                      # one .c per module
│   ├── vendor/                   # mongoose.c/.h, cJSON.c/.h
│   ├── tests/
│   ├── main.c
│   └── Makefile
├── frontend/
│   ├── src/
│   ├── public/
│   ├── mocks/                    # mock event files per lesson
│   └── vite.config.ts
├── docs/                         # these .md files
└── README.md
```

## 4. Backend setup

### 4.1 Vendored libraries

Both are single-file libraries. Download once into `backend/vendor/`:

```bash
cd backend && mkdir -p vendor && cd vendor
curl -O https://raw.githubusercontent.com/cesanta/mongoose/master/mongoose.c
curl -O https://raw.githubusercontent.com/cesanta/mongoose/master/mongoose.h
curl -O https://raw.githubusercontent.com/DaveGamble/cJSON/master/cJSON.c
curl -O https://raw.githubusercontent.com/DaveGamble/cJSON/master/cJSON.h
```

Commit them to the repo so nobody has to download again. Pin the version you downloaded in a `vendor/VERSIONS.txt`.

### 4.2 Makefile (reference)

```make
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -g -pthread -Iinclude -Ivendor
LDFLAGS = -pthread
SRC     = $(wildcard src/*.c) vendor/mongoose.c vendor/cJSON.c main.c
OBJ     = $(SRC:.c=.o)

all: memsim

memsim: $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

tsan:
	$(CC) $(CFLAGS) -fsanitize=thread $(SRC) -o memsim_tsan $(LDFLAGS)

asan:
	$(CC) $(CFLAGS) -fsanitize=address,undefined $(SRC) -o memsim_asan $(LDFLAGS)

test:
	$(MAKE) -C tests run

clean:
	rm -f $(OBJ) memsim memsim_tsan memsim_asan

.PHONY: all tsan asan test clean
```

### 4.3 Build and run

```bash
cd backend
make
./memsim --port 8080 --pool 1000 --policy first
```

Command-line flags:

| Flag | Default | Meaning |
|---|---|---|
| `--port` | 8080 | HTTP and WebSocket port |
| `--pool` | 1000 | Pool size in KB |
| `--policy` | first | `first`, `best` or `worst` |
| `--seed` | 42 | Random seed for workload generator |
| `--cli` | off | Run the terminal menu instead of the API server |

### 4.4 Smoke test

```bash
curl -s localhost:8080/api/snapshot | jq .
```

Expected: one free block spanning `0` to `pool-1`.

## 5. Frontend setup

First time only (creates the project):

```bash
npm create vite@latest frontend -- --template react-ts
cd frontend
npm install
npm install framer-motion recharts zustand
```

After that, any teammate runs:

```bash
cd frontend
npm install
npm run dev        # http://localhost:5173
```

### 5.1 Dev proxy (avoids CORS)

`frontend/vite.config.ts`:

```ts
import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

export default defineConfig({
  plugins: [react()],
  server: {
    proxy: {
      "/api": "http://localhost:8080",
      "/ws":  { target: "ws://localhost:8080", ws: true },
    },
  },
});
```

### 5.2 Mock mode (frontend without backend)

The frontend can run entirely from recorded event files, so UI work never waits on the backend.

```bash
VITE_USE_MOCK=true npm run dev
```

Mock files live in `frontend/mocks/` as `L1.events.json`, `L2.events.json`, and so on. Format is defined in `animation.md`.

## 6. Running everything together

Terminal 1:

```bash
cd backend && make && ./memsim --port 8080
```

Terminal 2:

```bash
cd frontend && npm run dev
```

Open `http://localhost:5173`.

## 7. Quality tooling

| Check | Command | Must be clean before merge |
|---|---|---|
| Compile warnings | `make` | Zero warnings |
| Memory leaks | `valgrind --leak-check=full ./memsim --cli` | Zero leaks |
| Data races (Helgrind) | `valgrind --tool=helgrind ./memsim --cli` | Zero races in safe mode |
| Data races (TSan) | `make tsan && ./memsim_tsan` | Zero reports in safe mode |
| Memory errors | `make asan && ./memsim_asan` | Zero reports |
| Unit tests | `make test` | All pass |
| Frontend types | `npm run build` | No TypeScript errors |
| Frontend lint | `npm run lint` | No errors |

> Do not run TSan or Helgrind on the deliberate **unsafe mode** (lesson L7). That mode races on purpose.

## 8. Troubleshooting

| Problem | Fix |
|---|---|
| `undefined reference to sem_init` or `pthread_*` | Add `-pthread` to both `CFLAGS` and `LDFLAGS` |
| Port already in use | `lsof -i :8080` then kill the process, or use `--port 8081` (and update the Vite proxy) |
| Browser shows CORS errors | You are not using the Vite proxy. Call `/api/...`, not `http://localhost:8080/api/...` |
| WebSocket closes immediately | Check the proxy has `ws: true`, and that the backend is running |
| Valgrind reports "still reachable" | Make sure shutdown joins all threads and frees the pool and queue |
| Animation out of sync with memory map | Frontend dropped an event. Check the resync logic in `animation.md` section 7 |
| Deadlock on exit | Verify the poison-pill request is sent and every blocked thread is woken (see `rules.md` R-C6) |

## 9. Git workflow quick start

```bash
git checkout -b feature/F1-allocation
# work, commit small and often
git push -u origin feature/F1-allocation
# open a pull request; another member reviews (see rules.md section 6)
```
