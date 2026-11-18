#include "predictor.h"

class GsharePredictor : public BranchPredictor {
  static constexpr unsigned HIST_BITS = 10;

  // Whatever the history register doesn't use goes to counters (2 bits each):
  // (65536 - 10) / 2 = 32763 entries -> 65526 + 10 = 65536 bits in total.
  static constexpr uint64_t TABLE_SIZE = (STORAGE_BUDGET_BITS - HIST_BITS) / 2;

  Table counters_{TABLE_SIZE, 2, 2, Unsigned, "2-bit counters"};
  Register history_{HIST_BITS, 0, Unsigned, "global history"};

  // table size is not a power of two, so use % instead of a bit mask
  uint64_t getIndex(uint64_t pc) const {
    return ((pc >> 2) ^ uint64_t(history_.get())) % TABLE_SIZE;
  }

 public:
  bool predict(uint64_t pc) override {
    return counters_.get(getIndex(pc)) >= 2;
  }

  void update(uint64_t pc, bool taken) override {
    // train the counter first, using the same history predict() used
    uint64_t i = getIndex(pc);
    if (taken)
      counters_.inc(i);
    else
      counters_.dec(i);
    // then push this outcome into the history
    history_.shiftIn(taken);
  }
};

REGISTER_PREDICTOR("gshare", GsharePredictor);