# Branch Predictors under a 64 Kbit Budget

Four classic branch predictors and one TAGE-style predictor of my own, written in C++. Each one must fit in 65,536 bits (8 KB) of storage.

**Author:** Aryan Rana, IIT Delhi  
**Course:** Systems Concepts (COL7001)  
**Full report:** [report.pdf](report.pdf)

## The question

A processor guesses which way each branch will go before it knows the answer. A wrong guess wastes work. We ask:

> With only 8 KB of storage, how few wrong guesses can a predictor make?

## The predictors

| File | Predictor | How it guesses | Bits used |
|---|---|---|---|
| [`onebit.cpp`](onebit.cpp) | 1-bit | Same as this branch's last outcome | 65,536 |
| [`twobit.cpp`](twobit.cpp) | 2-bit | A small counter per branch, so one odd outcome does not flip the guess | 65,536 |
| [`gshare.cpp`](gshare.cpp) | gshare | Combines the branch address with the last 10 outcomes of all branches | 65,536 |
| [`tournament.cpp`](tournament.cpp) | Tournament | Runs a local and a global predictor, and learns which to trust for each branch | 60,430 |
| [`mine.cpp`](mine.cpp) | **TAGE-style (my design)** | Uses the longest history that matches | 63,552 |

## How my predictor works

- **Base table:** 16,384 two-bit counters handle the easy branches.
- **Five tagged banks:** they look back 3, 7, 15, 32 and 64 outcomes. The longest bank with a matching tag makes the guess.
- **Tags:** they show whether an entry belongs to this branch, so most clashes fall back to a shorter bank instead of giving a wrong guess.
- **New-entry rule:** an entry that was just created has not learned anything yet, so the next match is used instead.
- **Useful bits:** they protect entries that have been helping from being replaced.

## Results

MPKI is the number of wrong guesses per 1,000 instructions. **Lower is better.** Accuracy is in brackets.

| Predictor | Synthetic average | LU (`lu_cb`) | LU (`lu_ncb`) |
|---|---|---|---|
| 1-bit | 70.42 (64.8%) | 23.82 (88.1%) | 1.99 (99.0%) |
| 2-bit | 48.03 (76.0%) | 11.94 (94.0%) | 1.11 (99.4%) |
| gshare | 27.36 (86.3%) | 11.75 (94.1%) | 1.14 (99.4%) |
| Tournament | 25.26 (87.4%) | 11.59 (94.2%) | 0.96 (99.5%) |
| **Mine** | **22.42 (88.8%)** | **0.81 (99.6%)** | **0.93 (99.5%)** |

The synthetic average covers six practice traces. The LU columns come from a real program (LU decomposition), with six traces each.

**Why it does so well on `lu_cb`:** it makes 14× fewer wrong guesses than the tournament predictor. In the trace I examined, one loop that runs 16 times makes up 84% of all branches. To guess when it ends, a predictor must look back at least 15 outcomes. My 32- and 64-outcome banks can do this, but the four classic designs, at the sizes used here, cannot.

## Limits

- On the `large` synthetic trace, which has about 20,000 different branches, the simple 2-bit predictor is better (52.55 against 61.18 MPKI).
- The tournament predictor is still slightly better on the `loops`, `alternate`, `biased` and `mixed` synthetic traces.
- LU is only one real program, so results on other programs may differ.

## Running the code

This repo has only the predictors and the report. The simulator (`bpsim`), its storage library and the traces were provided by the course and are not included, so the code does not build on its own.

If you have the course package, copy the `.cpp` files into its `predictors/` folder and run:

```bash
make
./bpsim -s mine                  # show storage used
./bpsim -p mine traces/*.gz      # show accuracy and MPKI
make check                       # check the storage rules
```

The other predictors are named `onebit`, `twobit`, `gshare` and `tournament`.

## Further reading

- A. Seznec and P. Michaud, "A case for (partially) TAgged GEometric history length branch prediction", *Journal of Instruction-Level Parallelism*, 2006. This is the original TAGE design.
