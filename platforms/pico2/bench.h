// Frame-budget benchmark (make BENCH=1, bench.c): runs instead of the
// card's normal loop and never returns.
#pragma once

[[noreturn]] void bench_run(void);
