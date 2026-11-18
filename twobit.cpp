#include "predictor.h"

class TwoBitPredictor : public BranchPredictor {
  // 2^15 entries x 2 bits = 65536 bits = full budget
  static constexpr unsigned INDEX_BITS = 15;
  static constexpr uint64_t TABLE_SIZE = 1ull << INDEX_BITS;

  // start at 2 (weakly taken): leans taken, but one not-taken flips it
  Table counters_{TABLE_SIZE, 2, 2, Unsigned, "2-bit counters"};

  static uint64_t getIndex(uint64_t pc) { return (pc >> 2) & (TABLE_SIZE - 1); }

 public:
  bool predict(uint64_t pc) override {
    return counters_.get(getIndex(pc)) >= 2;
  }

  void update(uint64_t pc, bool taken) override {
    uint64_t i = getIndex(pc);
    if (taken)
      counters_.inc(i);  // stops at 3
    else
      counters_.dec(i);  // stops at 0
  }
};

REGISTER_PREDICTOR("twobit", TwoBitPredictor);