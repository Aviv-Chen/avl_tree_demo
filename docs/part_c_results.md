# Part C: Empirical Experiments — Standard AVL (`k = 1`) vs Relaxed 4-AVL (`k = 4`)

- **Build:** `g++ 15.2.0 -std=c++17 -O2 -Wall -Wextra` (`cmake-build-release/wet_01.exe`, 0 warnings)
- **Methodology:** Each workload was pre-parsed and run cleanly (non-interleaved) via `--bench` for **7 runs** per case, taking the median by pure wall-clock time (`pureWallNs`, single `high_resolution_clock` span around the loop to eliminate per-op timer syscall overhead) alongside per-operation `high_resolution_clock` statistics (`count`, `min`, `max`, `avg`, `total`) from `AutoFleetRegistry`.
- **Reproduce:** `powershell -ExecutionPolicy Bypass -File scripts/part_c_bench.ps1 -Runs 7`
- **Visual `N = 25` files (load in `dashboard.html` Compare Mode for screenshots):**
  - `tests/part_c/case1_monotonic_25.txt`
  - `tests/part_c/case2_read_heavy_25.txt`
  - `tests/part_c/case3_churn_25.txt`
  - `tests/part_c/case4_mixed_hotspot_25.txt`

> **Implementation Note:** In `AVLTree::rebalanceUp`, the upward walk currently checks all ancestors up to `root_` without an early-stop `break` when subtree height is unchanged. Adding the 2-line early-stop (`if (sub_root->height == old_height) break;`) keeps all structural counters identical while speeding up update wall-clock times further.

---

## Executive Summary (All 4 Cases)

| Workload | Rotations `k=1` | Rotations `k=4` | Rot. Delta | Max H `k=1` / `k=4` | Visited Search `k=1` / `k=4` | Pure Wall `k=1` | Pure Wall `k=4` | Wall Delta |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Case 1:** Monotonic Ascending (`10k`) | 9,986 | 9,983 | **-0.03%** | 13 / 16 | 0 / 0 | 0.736 ms | 0.802 ms | **+9.04%** |
| **Case 2:** Read-Heavy 80/20 (`5k ins + 50k find`) | 3,417 | 548 | **-83.96%** | 14 / 19 | 621,477 / 690,763 (+11.15%) | 1.714 ms | 2.159 ms | **+25.94%** |
| **Case 3:** Local Churn (`4k base + 5k cycles`) | 32,795 | 446 | **-98.64%** | 13 / 18 | 65,000 / 85,000 (+30.77%) | 2.301 ms | 2.487 ms | **+8.08%** |
| **Case 4A:** Mixed Uniform (`10k`) | 2,693 | 349 | **-87.04%** | 13 / 16 | 49,182 / 52,221 (+6.18%) | 0.635 ms | 0.688 ms | **+8.46%** |
| **Case 4B:** Mixed Hot-Key 80/20 (`10k`) | 1,317 | 133 | **-89.90%** | 10 / 13 | 39,849 / 38,910 (-2.36%) | 0.428 ms | 0.430 ms | **+0.40%** |

---

## Case 1: Monotonic Sequential Insertion (`10001..20000`)

**Workload:** `tests/part_c/case1_monotonic_10k.txt` — 10,000 strictly ascending `INSERT` operations (no `REMOVE` or `FIND`).

| Metric | Engine 1 (`k = 1`) | Engine 2 (`k = 4`) | Delta (%) |
|---|---:|---:|---:|
| Final Nodes (`n`) | 10,000 | 10,000 | 0.00% |
| Current / Max Height | 13 / 13 | 16 / 16 | +23.08% |
| Single Rotations | 9,986 | 9,983 | **-0.03%** |
| Balancing Pointer Changes | 54,917 | 54,900 | -0.03% |
| Ordinary Pointer Changes | 19,999 | 19,999 | 0.00% |
| Height Updates | 29,967 | 59,950 | **+100.05%** |
| Nodes Visited (Update) | 123,617 | 153,569 | **+24.23%** |
| Avg Tree Node Depth | 12.36 | 12.36 | 0.00% |
| `INSERT` Per-Op Timing (min / avg / max / total) | 0 ns / 86.13 ns / 19,400 ns / 0.861 ms | 0 ns / 107.00 ns / 33,700 ns / 1.070 ms | +24.23% avg |
| Pure Batch Wall-Clock Time | **0.736 ms** | **0.802 ms** | **+9.04%** |

### Analysis Notes (1a & 1b)
- **1a — Rotation savings ratio:** `(9986 - 9983) / 9986 = 0.0003` (**0.03% savings** — virtually zero!).
  - *Why?* On strictly ascending inserts, relaxing `k` from `1` to `4` only delays the *first* `k - 1 = 3` rotations while building a 3-node-longer right spine. Once the right spine sits at the balance limit (`BF = -4`), every subsequent ascending insert still triggers a left rotation along the spine (`N - h ≈ 9,983` vs `9,986`).
  - Meanwhile, the 3-node-deeper right spine adds **~3 extra visited nodes on every single insertion** (`153,569 - 123,617 = 29,952 ≈ 3 × 10,000`, **+24.23%**) and **doubles height updates** (`59,950` vs `29,967`) because each insert propagates height increments through 4 spine nodes before rotating. Result: `4-AVL` is **+9.04% slower** in pure wall-clock time (and `+24.23%` slower in per-op average) with almost no rotation benefit.
- **1b — Visual structure (`N = 25`, `tests/part_c/case1_monotonic_25.txt`):**
  - Left subtrees peeled off the right spine are complete/perfectly balanced binary subtrees in **both** `k = 1` and `k = 4` (which is why overall average node depth stays identical at `12.36`!).
  - The visible difference is concentrated along the **right spine**, which is **3 levels deeper** in `k = 4` (`h = 7` vs `h = 4` at `N = 25`), holding an unrotated tail of up to 4 right-leaning nodes.

---

## Case 2: Read-Heavy Workload (5,000 Random Inserts + 50,000 80/20 `FIND`s)

**Workload:** `tests/part_c/case2_read_heavy_55k.txt` — 5,000 random `INSERT`s followed by 50,000 `FIND`s (80% on the 1,000 most recently inserted keys, 20% uniform across all 5,000 keys).

| Metric | Engine 1 (`k = 1`) | Engine 2 (`k = 4`) | Delta (%) |
|---|---:|---:|---:|
| Final Nodes (`n`) | 5,000 | 5,000 | 0.00% |
| Current / Max Height | 14 / 14 | 19 / 19 | +35.71% |
| Single Rotations | 3,417 | 548 | **-83.96%** |
| Balancing Pointer Changes | 18,163 | 3,160 | -82.60% |
| Height Updates | 13,427 | 11,788 | -12.21% |
| Nodes Visited (Search) | 621,477 | 690,763 | **+11.15%** |
| Avg Search Depth (`FIND`) | **12.43** | **13.82** | **+11.18%** |
| `INSERT` Per-Op Timing (min / avg / max / total) | 0 ns / 142.92 ns / 9,500 ns / 0.715 ms | 0 ns / 149.84 ns / 23,000 ns / 0.749 ms | +4.84% avg |
| `FIND` Per-Op Timing (min / avg / max / total) | 0 ns / 52.52 ns / 3,900 ns / 2.626 ms | 0 ns / 60.55 ns / 2,500 ns / 3.027 ms | **+15.29% avg** |
| Pure Batch Wall-Clock Time | **1.714 ms** | **2.159 ms** | **+25.94%** |

### Case 2b: Read-to-Write Ratio Crossover Sweep (5,000 Random Inserts + `R × 5,000` `FIND`s)

| Read:Write Ratio | `INSERT`s | `FIND`s | `k = 1` Pure Wall | `k = 4` Pure Wall | Delta (`k=4` vs `k=1`) | Faster Engine | Search Visited (`k=1` vs `k=4`) |
|---|---:|---:|---:|---:|---:|---|---:|
| `0:1` | 5,000 | 0 | 0.607 ms | 0.676 ms | +11.39% | **`k = 1` (AVL)** | 0 vs 0 |
| `1:1` | 5,000 | 5,000 | 0.775 ms | 0.808 ms | +4.22% | **`k = 1` (AVL)** | 62,342 vs 69,171 |
| `2:1` | 5,000 | 10,000 | 0.811 ms | 0.963 ms | +18.72% | **`k = 1` (AVL)** | 124,400 vs 138,354 |
| `4:1` | 5,000 | 20,000 | 1.074 ms | 1.300 ms | +21.06% | **`k = 1` (AVL)** | 248,530 vs 276,559 |
| `6:1` | 5,000 | 30,000 | 1.280 ms | 1.567 ms | +22.42% | **`k = 1` (AVL)** | 372,854 vs 413,995 |
| `8:1` | 5,000 | 40,000 | 1.537 ms | 1.874 ms | +21.91% | **`k = 1` (AVL)** | 497,362 vs 552,521 |
| `10:1` | 5,000 | 50,000 | 1.770 ms | 2.235 ms | +26.28% | **`k = 1` (AVL)** | 621,976 vs 692,057 |
| `15:1` | 5,000 | 75,000 | 2.304 ms | 2.969 ms | +28.88% | **`k = 1` (AVL)** | 932,193 vs 1,036,559 |
| `20:1` | 5,000 | 100,000 | 3.260 ms | 3.878 ms | +18.98% | **`k = 1` (AVL)** | 1,242,174 vs 1,381,310 |
| `30:1` | 5,000 | 150,000 | 3.921 ms | 5.338 ms | +36.13% | **`k = 1` (AVL)** | 1,864,713 vs 2,072,434 |

### Analysis Notes (2a & 2b)
- **2a:** `4-AVL` cuts rotations by **-83.96%** (`3,417 → 548`), but its looser height (`19` vs `14`) pushes average search depth from `12.43` to `13.82` (**+11.18%**) and average `FIND` latency from `52.52 ns` to `60.55 ns` (**+15.29%**). Especially for the 1,000 *most recently inserted* keys (80% of queries), those keys sit near the deep fringes of unrotated subtrees in `4-AVL`.
- **2b:** On native hardware (where in-cache pointer writes are cheap relative to pointer-chasing branch mispredictions), `4-AVL` does **not** save enough time during inserts to offset deeper searches — in fact, `k = 1` is already faster even at `0:1` (`0.607 ms` vs `0.676 ms`) and widens its lead dramatically to **+26% at `10:1`** and **+36% at `30:1`**.

---

## Case 3: Repeated Insertions & Removals (Local Churn)

**Workload:** `tests/part_c/case3_churn_49k.txt` — 4,000 randomly ordered spaced base keys (`10000..49990`, step 10), followed by 5,000 cycles of `INSERT 30001..30004`, `FIND 30004`, `REMOVE 30001..30004` (49,000 total ops).

| Metric | Engine 1 (`k = 1`) | Engine 2 (`k = 4`) | Delta (%) |
|---|---:|---:|---:|
| Final Nodes (`n`) | 4,000 | 4,000 | 0.00% |
| Current / Max Height | 13 / 13 | 18 / 18 | +38.46% |
| Single Rotations | 32,795 | 446 | **-98.64%** |
| Balancing Pointer Changes | 184,887 | 2,563 | **-98.61%** |
| Ordinary Pointer Changes | 72,999 | 82,999 | +13.70% |
| Height Updates | 80,832 | 149,519 | **+84.98%** |
| Nodes Visited (Search) | 65,000 (depth 13.00) | 85,000 (depth 17.00) | **+30.77%** |
| Nodes Visited (Update) | 538,026 | 617,720 | **+14.81%** |
| `INSERT` Per-Op Timing (avg / total) | 78.15 ns / 1.876 ms | 78.36 ns / 1.881 ms | +0.27% |
| `REMOVE` Per-Op Timing (avg / total) | 62.08 ns / 1.242 ms | 67.39 ns / 1.348 ms | +8.55% |
| `FIND` Per-Op Timing (avg / total) | 35.18 ns / 0.176 ms | 40.32 ns / 0.202 ms | +14.61% |
| Pure Batch Wall-Clock Time | **2.301 ms** | **2.487 ms** | **+8.08%** |

### Analysis Notes (3a & 3b)
- **3a — Massive rotation reduction:** **Yes!** `k = 4` cuts rotations by **-98.64%** (`32,795 → 446`) and balancing pointer changes by **-98.61%** (`184,887 → 2,563`). All `446` rotations in `4-AVL` came from building the initial 4,000-node base tree — **0 rotations** occurred during the entire 5,000 churn cycles, because inserting 4 consecutive keys (`30001..30004`) stays within the `|BF| <= 4` slack! In `k = 1`, every cycle oscillates across the `|BF| = 2` boundary (~6.5 rotations per cycle).
- **3b — Native wall-clock surprise (and preview of Part D!):** Even with 73× fewer rotations, `k = 4` is still **+8.08% slower** in native wall-clock time (`2.487 ms` vs `2.301 ms`). Why?
  1. The 4-deep unrotated chain makes every churn traversal walk deeper (`Nodes Visited Update +14.81%`, `FIND depth 17 vs 13 = +30.77%`).
  2. Every insert/remove ripples **height updates** up the chain without rotating (`Height Updates: 149,519 vs 80,832 = +84.98%`!).
  3. On native x86 hardware, in-L1-cache pointer swaps during a rotation are cheap compared to extra traversal steps + height writes. *(In Part D, when writes cost 3× reads or rotations cost 10× reads, this balance shifts dramatically!)*

---

## Case 4: Uniform vs Skewed Hot-Key Mixed Operations (10,000 Ops Each)

**Workloads:** `35% INSERT`, `35% FIND`, `15% UPDATE_STATUS`, `15% REMOVE`.
- **4A (Uniform):** `tests/part_c/case4_mixed_uniform_10k.txt` — random plates in `[100000, 999999]`.
- **4B (Hot-Key 80/20):** `tests/part_c/case4_mixed_hotspot_10k.txt` — 80% targeting a narrow 200-plate cluster `[500000, 500199]`, 20% uniform in `[100000, 999999]`.

| Metric | 4A Uniform (`k = 1`) | 4A Uniform (`k = 4`) | 4A Delta | 4B Hot-Key (`k = 1`) | 4B Hot-Key (`k = 4`) | 4B Delta |
|---|---:|---:|---:|---:|---:|---:|
| Final Nodes (`n`) | 2,643 | 2,643 | 0.00% | 698 | 698 | 0.00% |
| Max Observed Height | 13 | 16 | +23.08% | 10 | 13 | +30.00% |
| Single Rotations | 2,693 | 349 | **-87.04%** | 1,317 | 133 | **-89.90%** |
| Balancing Pointer Changes | 14,365 | 2,002 | -86.06% | 7,011 | 764 | -89.10% |
| Height Updates | 10,263 | 9,356 | -8.84% | 5,118 | 4,596 | -10.20% |
| Nodes Visited (Search) | 49,182 | 52,221 | +6.18% | 39,849 | 38,910 | **-2.36%** |
| Nodes Visited (Update) | 50,273 | 53,042 | +5.51% | 40,966 | 40,015 | **-2.32%** |
| `FIND` Avg Latency | 44.09 ns | 43.74 ns | -0.79% | 34.92 ns | 36.75 ns | +5.24% |
| `UPDATE_STATUS` Avg Latency | 39.01 ns | 41.36 ns | +6.02% | 38.49 ns | 37.36 ns | -2.94% |
| Pure Batch Wall-Clock Time | **0.635 ms** | **0.688 ms** | **+8.46%** | **0.428 ms** | **0.430 ms** | **+0.40%** |

### Analysis Notes (4a & 4b)
- **4a — Uniform vs Hot-Key impact:** Under the skewed hot-key workload, 80% of operations recycle the same 200 plates (many `INSERT`s become in-place updates rather than structural insertions), cutting final tree size (`2,643 → 698`), lowering `Max Observed Height` by 3 levels in both engines (`13 → 10` for `k = 1`, `16 → 13` for `k = 4`), and cutting rotations roughly in half for `k = 1` (`2,693 → 1,317`) and by ~62% for `k = 4` (`349 → 133`, an **-89.90%** gap!).
- **4b — Effect of narrow key-range concentration on `FIND` & `UPDATE_STATUS`:**
  - Concentrating 80% of accesses into the narrow `[500000, 500199]` range puts almost all hot keys into one small contiguous subtree that stays **hot in CPU L1 cache**.
  - Even though `4-AVL` has a higher *maximum* height (`13` vs `10`), the hot subtree happens to sit closer to the root in `4-AVL` (`Nodes Visited Search: 38,910 vs 39,849 = -2.36%`), completely erasing `4-AVL`'s wall-clock penalty (`0.428 ms` vs `0.430 ms`, essentially tied at `+0.40%`), with both `FIND` (~35–37 ns) and `UPDATE_STATUS` (~37–38 ns) performing nearly identically across both engines.
