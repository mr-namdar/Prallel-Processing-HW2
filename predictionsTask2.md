# predictions.md - written BEFORE the Task 2 performance sweep (commit it first, never edit afterwards)

Machine: Intel 12th-gen hybrid CPU, real machine (bare metal). All runs pinned to the P-core set,
H = hardware threads of that set. G=1024 means two 8 MiB buffers (16 MiB total), G=2048 means 2 x 32 MiB = 64 MiB.
Format: I predict (number) -> because (one cause) -> I will check it with (one test/counter).

## 2a. Loop order (row-based vs column-based, G=1024, K=100, N=2 and N=H)
- Prediction: row-based is faster at both N. Column-based is roughly 2-4x slower (MLUPS about 2-4x lower).
- Because: the layout is row-major, so the column loop jumps by C*8 = 8 KiB between consecutive accesses. Each cache line
  (8 doubles) is touched once per column pass and has to be re-fetched from L2/L3 for the next 7 columns, and
  the inner loop cannot be vectorised. The row loop reads consecutive addresses and uses all 8 doubles of each line.
- Check: perf stat at H: L1-dcache-load-misses per lattice update should be several times higher for the column version
  than for the row version; IPC lower for the column version.
- False sharing: I predict it is NOT visible. Threads own blocks of columns, so a cache line at a block boundary
  is shared by two threads only in the old (read-only) buffer; both write different elements of the new buffer, and at most one line per row
  at each block boundary is affected. The test would be: compare the column version with a column-block size that is a multiple of 8 columns.

## 2b. Scheduling (row version, N=H, G=1024, K=100)
- Prediction: static (no chunk) is the fastest or within noise of the fastest.
  dynamic,1 is slowest: about 10-30% slower than static. static,1 and guided,1 are within about 5-10% of static.
  dynamic,16 is within about 5% of static.
- Because: every interior row costs the same (same number of cells, same arithmetic), so there is no load imbalance for
  dynamic scheduling to fix. One row is about 1000 cell updates (roughly a microsecond), which is the same order of magnitude as
  the cost of grabbing a chunk from the shared iteration counter. dynamic,1 pays this about 1000 times per timestep with
  H threads competing for the counter. Bigger chunks amortise it. static,1 gives every thread interleaved rows, which loses
  some locality between neighbouring rows.
- Check: compare time and MLUPS across the five schedules; the cost per row difference between dynamic,1 and static
  (time difference / (1022 rows x K)) is the scheduling overhead per chunk.

## 2c. Tiling (16x16, 32x32, 64x64 vs untiled rows, N=H, K=100, G=1024 and 2048)
- Prediction: tiling does NOT give a clear speedup. At G=1024 untiled is the best or tied. 16x16 is the slowest
  (about 5-20% slower than untiled), 64x64 is the closest to untiled. At G=2048 I expect at most a small gain (under 10%) for 32x32
  or 64x64, because there is no temporal reuse: each timestep still streams through both buffers once.
- Because: one Jacobi timestep has no data reuse except the three neighbouring rows, and the untiled row sweep already
  gets that reuse. Tiles add loop overhead and shorter inner loops (16 doubles = 2 cache lines per row of a tile) and partial tiles at the border.
  At G=2048 the grid (64 MiB) is larger than the last-level cache, so the run is limited by memory bandwidth, which tiling does not change.
- Does the best tile depend on grid size? I predict weakly: 32 or 64 at both sizes, with differences of a few percent.
- Check: profile the best tile and untiled at G=2048 (L1 and cache misses per update, IPC). If tiling does not reduce misses per
  update, then it only added overhead.
