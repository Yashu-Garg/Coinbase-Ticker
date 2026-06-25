# Verification

Build and test output from a clean `cmake -G Ninja .. && ninja` in `build/`.

## Unit tests

```bash
cd build && ctest --verbose
```

Full log: [`../verification/ctest.log`](../verification/ctest.log) (20/20 passed)

## Replay regression

```bash
./ticker --config=../config.replay.json
diff ../logs/expected_stats.csv ../testdata/expected_stats.csv
```

Full log: [`../verification/replay.log`](../verification/replay.log), [`../verification/diff.log`](../verification/diff.log)

## Regenerate

From `build/` (strip absolute paths so logs stay repo-relative):

```bash
mkdir -p ../verification ../logs
ROOT="$(cd .. && pwd)"
ctest --verbose 2>&1 | sed "s|${ROOT}/||g" | tee ../verification/ctest.log
./ticker --config=../config.replay.json 2>&1 | tee ../verification/replay.log
diff ../logs/expected_stats.csv ../testdata/expected_stats.csv && echo "CSV OK" | tee ../verification/diff.log
```
