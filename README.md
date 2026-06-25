# Coinbase Ticker

C++ service that subscribes to the Coinbase Exchange ticker WebSocket, parses trade prices, and computes exact sliding-window **mean**, **median**, **high**, and **low** per symbol. Output is written to CSV.

Default symbols: `BTC-USD`, `ETH-USD`, `SOL-USD`. Default windows: 5 minutes and 1 hour (configurable in JSON, no rebuild).

---

## Prerequisites

- macOS or Linux
- CMake ≥ 3.16, Ninja, C++20 compiler
- Boost (Beast), OpenSSL, simdjson, Catch2

**macOS (Homebrew):**

```bash
brew install cmake ninja boost openssl simdjson catch2 pkg-config
```

---

## 1. Clone

```bash
git clone https://github.com/Yashu-Garg/Coinbase-Ticker.git
cd Coinbase-Ticker
```

---

## 2. Build

```bash
mkdir -p build && cd build
cmake -G Ninja ..
ninja
```

Produces:

| Binary | Path |
|--------|------|
| Main app | `build/ticker` |
| Tests | `build/tests/ticker_tests` |

---

## 3. Run unit tests

```bash
cd build
ctest --verbose
```

Expected: `100% tests passed, 0 tests failed out of 20`.

---

## 4. Replay (offline, no network)

Runs the full pipeline against a saved JSONL feed and writes CSV output.

```bash
cd build
./ticker --config=../config.replay.json
```

Expected stderr:

```
Replay complete: 2122 messages read, 0 parse errors, 0 log records dropped.
Output written to ../logs/expected_stats.csv
```

Verify output matches the golden file:

```bash
diff ../logs/expected_stats.csv ../testdata/expected_stats.csv
```

No output from `diff` means success.

---

## 5. Live feed (requires network)

Connects to `wss://ws-feed.exchange.coinbase.com`. No API key needed for the public ticker channel.

```bash
cd build
./ticker --config=../config.json
```

Press **Ctrl-C** to stop. CSV is written to `logs/ticker_stats.csv`.

Startup prints the loaded config to stderr. WebSocket errors exit the process (reconnect is not implemented).

---

## 6. Regenerate verification logs

For reviewers — reruns tests + replay + diff and saves repo-relative logs under `verification/`:

```bash
cd build
mkdir -p ../verification ../logs
ROOT="$(cd .. && pwd)"

ctest --verbose 2>&1 | sed "s|${ROOT}/||g" | tee ../verification/ctest.log
./ticker --config=../config.replay.json 2>&1 | tee ../verification/replay.log
diff ../logs/expected_stats.csv ../testdata/expected_stats.csv && echo "CSV OK" | tee ../verification/diff.log
```

Pre-generated logs are already committed:

| Log | What it shows |
|-----|----------------|
| [`verification/ctest.log`](verification/ctest.log) | 20/20 unit tests passed |
| [`verification/replay.log`](verification/replay.log) | Replay run summary |
| [`verification/diff.log`](verification/diff.log) | Golden CSV match |

---

## Configuration

Edit `config.json` (live) or `config.replay.json` (offline) and rerun — **no rebuild**.

| Field | Live (`config.json`) | Replay (`config.replay.json`) |
|-------|----------------------|-------------------------------|
| `symbols` | Pairs to track | Same |
| `window_durations_secs` | e.g. `[300, 3600]` = 5m + 1h | Same |
| `output_dir` / `output_file` | CSV destination | Same |
| `replay_path` | `null` | Path to JSONL feed |
| `ws_host` / `ws_port` | WebSocket endpoint | Ignored |

Example — add a 15-minute window without recompiling:

```json
"window_durations_secs": [300, 900, 3600]
```

---

## Project layout

```
include/ticker/     Headers (feed, pipeline, window stats, logging)
src/                Implementations
tests/              Catch2 unit tests
testdata/           Replay feed + expected CSV
verification/       Committed test/replay logs
docs/               Architecture and verification notes
config.json         Live settings
config.replay.json  Offline replay settings
```

---

## Further reading

- [docs/architecture.md](docs/architecture.md) — algorithms, threading, design trade-offs
- [docs/verification.md](docs/verification.md) — verification workflow
