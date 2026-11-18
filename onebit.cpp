#include "predictor.h"

class OneBitPredictor : public BranchPredictor {
  static constexpr unsigned INDEX_BITS = 16;
  static constexpr uint64_t TABLE_SIZE = 1ull << INDEX_BITS;

  Table lastOutcome_{TABLE_SIZE, 1, 1, Unsigned, "last outcome bits"};

  static uint64_t getIndex(uint64_t pc) { return (pc >> 2) & (TABLE_SIZE - 1); }

 public:
  bool predict(uint64_t pc) override {
    return lastOutcome_.get(getIndex(pc)) == 1;
  }
  void update(uint64_t pc, bool taken) override {
    lastOutcome_.set(getIndex(pc), taken ? 1 : 0);
  }
};

REGISTER_PREDICTOR("onebit", OneBitPredictor);