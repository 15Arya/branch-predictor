#include "predictor.h"

class TournamentPredictor : public BranchPredictor {
  static constexpr unsigned LHT_INDEX_BITS = 11;   // 2048 local history entries
  static constexpr unsigned LOCAL_HIST_BITS = 10;  // each remembers 10 outcomes
  static constexpr unsigned LOCAL_CTR_BITS = 3;    // local counters are 0..7
  static constexpr unsigned GLOBAL_BITS = 14;      // global history and global index
  static constexpr unsigned CHOOSER_BITS = 11;     // 2048 chooser counters

  static constexpr uint64_t LHT_MASK = (1ull << LHT_INDEX_BITS) - 1;
  static constexpr uint64_t LOCAL_MASK = (1ull << LOCAL_HIST_BITS) - 1;
  static constexpr uint64_t GLOBAL_MASK = (1ull << GLOBAL_BITS) - 1;
  static constexpr uint64_t CHOOSER_MASK = (1ull << CHOOSER_BITS) - 1;
  static constexpr int64_t LOCAL_THRESHOLD = 4;    // 4..7 = taken, 0..3 = not taken

  Table localHist_{1ull << LHT_INDEX_BITS, LOCAL_HIST_BITS, 0, Unsigned, "local histories"};
  Table localCtr_{1ull << LOCAL_HIST_BITS, LOCAL_CTR_BITS, LOCAL_THRESHOLD, Unsigned,
                  "local counters"};
  Table globalCtr_{1ull << GLOBAL_BITS, 2, 2, Unsigned, "global counters"};
  Table chooser_{1ull << CHOOSER_BITS, 2, 2, Unsigned, "chooser"};
  Register globalHist_{GLOBAL_BITS, 0, Unsigned, "global history"};

  // ---- index helpers ----
  uint64_t lhtIndex(uint64_t pc) const { return (pc >> 2) & LHT_MASK; }

  uint64_t localIndex(uint64_t pc) const {
    // this branch's own recent pattern picks the counter
    return uint64_t(localHist_.get(lhtIndex(pc)));
  }

  uint64_t globalIndex(uint64_t pc) const {
    return ((pc >> 2) ^ uint64_t(globalHist_.get())) & GLOBAL_MASK;
  }

  uint64_t chooserIndex(uint64_t pc) const { return (pc >> 2) & CHOOSER_MASK; }

  // ---- the two component predictions ----
  bool localPredict(uint64_t pc) const {
    return localCtr_.get(localIndex(pc)) >= LOCAL_THRESHOLD;
  }

  bool globalPredict(uint64_t pc) const {
    return globalCtr_.get(globalIndex(pc)) >= 2;
  }

 public:
  bool predict(uint64_t pc) override {
    bool useGlobal = chooser_.get(chooserIndex(pc)) >= 2;
    return useGlobal ? globalPredict(pc) : localPredict(pc);
  }

  void update(uint64_t pc, bool taken) override {
    // 1. recompute both predictions with the OLD histories (same as predict saw)
    bool localGuess = localPredict(pc);
    bool globalGuess = globalPredict(pc);

    // 2. chooser learns only when the two disagree (otherwise nothing to learn)
    if (localGuess != globalGuess) {
      uint64_t c = chooserIndex(pc);
      if (globalGuess == taken)
        chooser_.inc(c);  // global was right -> lean towards global
      else
        chooser_.dec(c);  // local was right  -> lean towards local
    }

    // 3. train both component counters
    uint64_t li = localIndex(pc);
    uint64_t gi = globalIndex(pc);
    if (taken) {
      localCtr_.inc(li);
      globalCtr_.inc(gi);
    } else {
      localCtr_.dec(li);
      globalCtr_.dec(gi);
    }

    // 4. finally shift the outcome into both histories
    uint64_t t = lhtIndex(pc);
    uint64_t newLocal = ((uint64_t(localHist_.get(t)) << 1) | (taken ? 1 : 0)) & LOCAL_MASK;
    localHist_.set(t, newLocal);
    globalHist_.shiftIn(taken);
  }
};

REGISTER_PREDICTOR("tournament", TournamentPredictor);