# ticker — architecture

## Executive Summary

High-frequency sliding-window stats aggregator for Coinbase ticker data. Subscribes to WebSocket (BTC-USD, ETH-USD, SOL-USD), computes exact mean/median/high/low over configurable windows (e.g., 5-min, 1-hr), logs to CSV. Designed for **zero blocking on the I/O thread**, **exact statistics** (not approximate), and **low-latency stat updates** on the I/O thread.

**Key metrics:**
- I/O thread: no locks; median uses node-based `std::multiset` (heap alloc per insert/erase)
- Async logger thread: lock-free SPSC queue, 200µs drain interval
- Stats: O(log N) insert/erase, O(1) reads (mean, median, range)
- Multi-symbol: per-symbol isolation, concurrent stats

---

## Architecture

### High-Level Data Flow

```
Coinbase WebSocket (JSON)
         ↓
WebSocketClient (TLS, simdjson parsing)
         ↓ on_message
Processor (per-symbol window routing)
         ↓
SlidingWindow (4 algorithms in lockstep)
  ├─ RunningMean (O(1))
  ├─ TwoHeapMedian / two-heap (O(log N) update, O(1) read)
  ├─ MonotonicRange (O(1) amortized)
  └─ RingBuffer history (FIFO for eviction)
         ↓
CsvWriter (try_push to SPSC queue)
         ↓ [separate logger thread]
SPSC Ring Queue (lock-free)
         ↓ [logger thread polls every 200µs]
CSV File (buffered, flushed)
```

### Two-Thread Design

| Thread | Role | Synchronization |
|--------|------|-----------------|
| **I/O Thread** | Parse JSON, compute stats, queue log records | None (single-threaded) |
| **Logger Thread** | Drain queue, buffer, flush to file | Lock-free SPSC queue (acquire/release on cross-thread index checks) |

**Why two threads?**
- I/O thread never blocks on file I/O (keeps latency predictable)
- Logger thread handles jittery disk writes asynchronously
- No locks needed: SPSC (one producer, one consumer) uses relaxed loads on thread-local indices and acquire/release when checking the other thread's index

---

## Algorithms & Design Choices

### 1. Mean (Exact, O(1) Read)

**Implementation:** `RunningMean` — running sum + count

```cpp
void insert(int64_t price_micros) { sum_micros_ += price_micros; ++count_; }
void erase(int64_t price_micros) { sum_micros_ -= price_micros; --count_; }
double mean() { return sum_micros_ / (double)count_; }
```

**Why:** 
- **Exact arithmetic**: Integer sum never drifts; rounding only at division
- **O(1)**: All operations constant time
- **Safe**: Overflow boundary is 360M events at $10M each (never reached in practice)

---

### 2. High/Low Range (Exact, O(1) Amortized)

**Implementation:** `MonotonicRange` — two monotonic deques (max and min)

**Classic "sliding window maximum" technique:**
- Maintain a deque of candidates for the current maximum
- When new element arrives: pop smaller elements from back (they can't be max)
- Add new element to back
- Expired elements pop from front
- Front of deque is always the max (same logic for min)

**Why:**
- **Exact**: True max/min, not approximate
- **O(1) amortized**: Each element enters once, exits at most once (O(N) total work for N events)
- **No allocation**: Uses fixed-size circular deque (`RingBuffer`)
- **Assumption**: Timestamps non-decreasing per symbol (Coinbase guarantees this)

**Example: V-shape price pattern [100, 99, 98, 97, 96, 97, 98, 99, 100]**
- Max deque candidates: [100] → [100] → [100] → [100] → [100] → [100] → [100] → [100] → [100]
- Front always 100 (exact max) ✓

---

### 3. Median (Exact, O(log N) Update, O(1) Read)

**Implementation:** `TwoHeapMedian` — two balanced heaps (lower + upper halves, `std::multiset`)

**Invariant:**
- `max(lower) ≤ min(upper)`
- `|lower| == |upper|` or `|lower| == |upper| + 1`

**Operations:**
```cpp
void insert(int64_t price) {
    if (lower.empty() || price <= *lower.rbegin()) {
        lower.insert(price);  // O(log N)
    } else {
        upper.insert(price);  // O(log N)
    }
    rebalance();  // O(1) amortized: moves at most 1 element
}

double median() {
    if (total % 2 == 1) {
        return *lower.rbegin();  // Odd: middle element, O(1)
    } else {
        // Even: average two middle elements
        return (*lower.rbegin() + *upper.begin()) / 2.0;  // O(1)
    }
}
```

**Why two-heap:**
- Exact median on raw micro-dollar prices
- O(1) median lookup on the hot read path
- O(log N) insert/erase; no tick-size bucketing or coordinate compression
- Trade-off: `std::multiset` allocates a node per insert (exactness over zero-alloc)

For N=20,000 trades, log N ≈ 15.

---

### 4. Window Eviction Coordinator

**Implementation:** `SlidingWindow::evict_older_than()`

**Design:** Single `history_` deque maintains true window contents by timestamp. All algorithms evict based on this source of truth.

```cpp
void on_tick(const Tick& t) {
    // 1. Compute eviction boundary
    evict_older_than(t.timestamp_ns - window_duration_ns_);
    
    // 2. Insert tick into all algorithms
    history_.push_back({t.timestamp_ns, t.price_micros});
    mean_.insert(t.price_micros);
    range_.insert(t.timestamp_ns, t.price_micros);
    median_.insert(t.price_micros);
}

void evict_older_than(int64_t cutoff_ns) {
    while (!history_.empty() && history_.front().timestamp_ns < cutoff_ns) {
        const auto e = history_.front();
        mean_.erase(e.price_micros);
        median_.erase(e.price_micros);
        history_.pop_front();
    }
    range_.evict_older_than(cutoff_ns);
}
```

**Why:**
- **Single point of eviction**: Ensures all algorithms see identical window boundaries
- **Decoupled**: Each algorithm handles its own eviction logic
- **Predictable**: Eviction cost proportional to number of expired ticks, not window size

---

## Data Flow Example: BTC-USD, 5-min window

```
Raw JSON from Coinbase:
  {"type":"ticker","product_id":"BTC-USD","price":"64998.26",
   "time":"2026-06-22T14:00:00.336435Z","trade_id":500000002}

Parsed:
  product_id = "BTC-USD"
  price_micros = 64998260000
  timestamp_ns = 1761277200336435000
  trade_id = 500000002

Routed to: windows_["BTC-USD"][300s]

Updated (all at once):
  mean.insert(64998260000)
    → sum_ += 64998260000, ++count_
  median.insert(64998260000)
    → inserted into multiset (lower or upper)
    → rebalanced if needed
  range.insert(ns, price)
    → pushed to max_dq and min_dq
  history.push_back({ns, price})

Read (all O(1)):
  mean_result = sum_ / count_
  median_result = *lower_.rbegin()
  high_result = *max_dq_.front().price
  low_result = *min_dq_.front().price

Formatted CsvRow:
  timestamp_ns = 1761277200336435000
  trade_id = 500000002
  product_id = "BTC-USD"
  window_seconds = 300
  trade_price = 64998.26
  mean = 64995.37 (from mean_result / 1e6)
  median = 64992.48
  high = 64998.26
  low = 64989.72
  count = 3

Queued:
  logger_.log(record)  ← try_push to SPSC queue (never blocks; drops if full)

Logger thread drains every 200µs:
  while (queue_.try_pop(rec)) {
    write_record(rec);  // CSV formatting
  }
  fflush();  // Buffered I/O
```

---

## Configuration

**File:** `config.json`

```json
{
  "symbols": ["BTC-USD", "ETH-USD", "SOL-USD"],
  "window_durations_secs": [300, 3600],
  "output_dir": "logs",
  "output_file": "ticker_stats.csv",
  "replay_path": null,
  "ws_host": "ws-feed.exchange.coinbase.com",
  "ws_port": "443"
}
```

| Field | Purpose |
|-------|---------|
| `symbols` | Trading pairs (public Coinbase ticker channel) |
| `window_durations_secs` | Sliding window durations (converted to ns internally) |
| `output_dir` | CSV output directory |
| `output_file` | CSV filename |
| `replay_path` | Optional: path to JSONL replay file (bypasses WebSocket) |
| `ws_host`, `ws_port` | WebSocket endpoint (live mode only) |

**Why JSON config:** Symbols, windows, output paths, and live/replay mode are runtime parameters — edit JSON and rerun, no rebuild. Paths resolve relative to the config file directory (see `src/config/settings.cpp`).

---

## Testing Strategy

**20 test cases** covering:

1. **Core correctness** (Catch2):
   - Mean exactness under insert/erase
   - Range tracking with eviction
   - Median with rebalancing
   - Window eviction boundaries
   - Naive-reference oracle for integrated sliding-window stats
   - Five-minute window checkpoints

2. **Edge cases**:
   - Duplicates in median (same price multiple times)
   - Monotonic patterns (all increasing, decreasing, V-shape)
   - Large datasets (100+ ticks)
   - Window boundary conditions
   - Multi-symbol isolation

3. **Integration**:
   - Parser (full exchange payload, malformed fields, non-ticker messages)
   - Config load (live vs replay)
   - SPSC queue (FIFO across threads)
   - Replay mode (exact output match)

**Run tests:**
```bash
cd build && ctest --verbose
```

---

## Performance Characteristics

Order-of-magnitude design targets below — not benchmarked in this repo. Median dominates cost due to multiset node allocation.

### Per-Tick Latency (I/O Thread, estimates)

| Component | Time (est.) | Cost |
|-----------|------|------|
| simdjson parse | ~1µs | On-demand parsing (not full doc) |
| Mean insert | O(1) | 2 integer operations |
| Median insert | O(log N) | `std::multiset` insert + heap alloc |
| Range insert | O(1) amortized | Deque operations |
| CsvRow format | small | sprintf-style formatting |
| Queue push | small | acquire/release on SPSC indices |

### Memory Footprint (Per Window Per Symbol)

| Component | Memory |
|-----------|--------|
| `RunningMean` (2 int64) | 16 bytes |
| `TwoHeapMedian` (2 multisets, ~40N) | ~840KB per 20k ticks |
| `MonotonicRange` (2 deques, ~40N) | ~800KB per 20k ticks |
| History deque | ~480KB per 20k ticks |
| **Total** | ~2MB per 20k-tick window |

**For 3 symbols × 2 windows = 6 windows:** ~12MB (reasonable)

### Queue Throughput & CSV Backpressure

- **SPSC queue capacity**: 2^16 = 65,536 slots
- **I/O producer**: Non-blocking `try_push`; never waits on the logger
- **Logger consumer**: Drains every 200µs; buffered file I/O
- **Overflow behavior**: If the queue is full, the CSV row is **dropped** (not retried). `dropped_count` is incremented and reported at shutdown. Stats on the I/O thread are still correct — only the async log line is lost. At normal Coinbase rates this is rare (0 drops in replay verification); sustained bursts faster than the logger can drain could lose rows.

---

## Assumptions & Limitations

1. **Timestamps non-decreasing per symbol** (Required for monotonic range)
   - Coinbase feed guarantees this; noted in README

2. **No out-of-order ticks** (By design)
   - Production resilience (reconnect, sequence-gap detection) out of scope

3. **WebSocket errors exit the process** (By design)
   - Any WS close or error terminates the run; reconnect is out of scope

4. **CSV logging is best-effort under load**
   - Hot-path stats are always updated; CSV rows may be dropped when the SPSC queue is full (see Queue Throughput above)

5. **Exact price parsing** (Fixed-point int64)
   - Handles up to $1 trillion with 1-microsecond precision

6. **Single machine** (No distributed consensus needed)
   - Stats computed in-process; no network distribution

7. **Bounded window size** (All O(log N) or O(1) amortized)
   - Typical windows: 10k–100k ticks; memory usage proportional

---

## Why This Design?

### I/O Thread: Zero Blocking

- **Problem**: File I/O and locks introduce unpredictable latency spikes (100µs–1ms)
- **Solution**: Offload I/O to separate thread via lock-free queue
- **Benefit**: Ticker processing never blocked on disk I/O; latency stays predictable on the I/O thread

### Exact Statistics, Not Approximate

- **Problem**: Approximate histograms (t-digests, HyperLogLog) have bounded error
- **Solution**: Use exact algorithms (multisets, deques) for all stats
- **Benefit**: Exact median/mean — no approximation error to bound

### O(log N) or O(1) per Operation

- **Problem**: O(N) algorithms (naive sort per window) become 10ms at N=20k
- **Solution**: Maintain sorted structure (multiset) or monotonic deque
- **Benefit**: Predictable, scalable latency; works for 100k+ ticks if needed

### Multi-Symbol Per-Symbol Isolation

- **Problem**: Shared state between BTC/ETH stats causes cross-contamination under bugs
- **Solution**: Separate `SlidingWindow` per (symbol, window_duration) pair
- **Benefit**: Can reason about correctness per symbol; no shared mutable state

### Lock-Free SPSC Queue

- **Problem**: Mutexes/condition variables invoke kernel scheduler (futex); unpredictable
- **Solution**: One producer (I/O), one consumer (logger); acquire/release on cross-thread index checks
- **Benefit**: I/O thread never blocks on a mutex; predictable hot-path behavior

---
