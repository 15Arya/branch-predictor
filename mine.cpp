#include "predictor.h"

class MyPredictor : public BranchPredictor {
  static constexpr unsigned BASE_BITS = 14;
  static constexpr uint64_t BASE_SIZE = 1ull << BASE_BITS;

  static constexpr unsigned NUM_BANKS = 5;
  static constexpr unsigned BANK_BITS = 9;
  static constexpr uint64_t BANK_SIZE = 1ull << BANK_BITS;
  static constexpr unsigned TAG_BITS = 8;
  static constexpr unsigned HIST_LEN[NUM_BANKS] = {3, 7, 15, 32, 64};

  // 3-bit counters: 0..3 = not taken, 4..7 = taken
  static constexpr int64_t CTR_TAKEN = 4;

  Table base_{BASE_SIZE, 2, 2, Unsigned, "base counters"};
  Table tags_{NUM_BANKS * BANK_SIZE, TAG_BITS, 0, Unsigned, "tags"};
  Table ctrs_{NUM_BANKS * BANK_SIZE, 3, CTR_TAKEN, Unsigned, "tagged counters"};
  Table useful_{NUM_BANKS * BANK_SIZE, 1, 0, Unsigned, "useful bits"};
  Register history_{64, 0, Unsigned, "global history"};

  // ---- hashing helpers ----

  // drop the 2 alignment bits but keep them mixed in, so it also works
  // if the real traces have branches at any byte address (x86)
  static uint64_t pcHash(uint64_t pc)
  { return pc >> 2; }

  // squeeze the newest `len` history bits down to `bits` bits by XORing chunks
  static uint64_t fold(uint64_t hist, unsigned len, unsigned bits) {
    if (len < 64) hist &= (1ull << len) - 1;
    uint64_t out = 0;
    while (hist != 0) {
      out ^= hist & ((1ull << bits) - 1);
      hist >>= bits;
    }
    return out;
  }

  uint64_t baseIndex(uint64_t pc) const { return pcHash(pc) & (BASE_SIZE - 1); }

  // position of this branch's entry in bank b
  uint64_t bankIndex(unsigned b, uint64_t pc) const {
    uint64_t p = pcHash(pc);
    uint64_t h = fold(uint64_t(history_.get()), HIST_LEN[b], BANK_BITS);
    return b * BANK_SIZE + ((p ^ (p >> BANK_BITS) ^ h) & (BANK_SIZE - 1));
  }

  // tag uses a different hash than the index, so two branches that land in
  // the same row usually still have different tags
  uint64_t bankTag(unsigned b, uint64_t pc) const {
    uint64_t hist = uint64_t(history_.get());
    uint64_t h1 = fold(hist, HIST_LEN[b], TAG_BITS);
    uint64_t h2 = fold(hist, HIST_LEN[b], TAG_BITS - 1);
    return (pcHash(pc) ^ h1 ^ (h2 << 1)) & ((1ull << TAG_BITS) - 1);
  }

  // ---- lookup ----

  // provider = longest-history bank whose tag matches (-1 = none, use base)
  // altBank  = next matching bank below the provider  (-1 = base)
  void findBanks(uint64_t pc, int& provider, int& altBank) const {
    provider = -1;
    altBank = -1;
    for (int b = NUM_BANKS - 1; b >= 0; --b) {
      if (uint64_t(tags_.get(bankIndex(b, pc))) == bankTag(b, pc)) {
        if (provider < 0) {
          provider = b;
        } else {
          altBank = b;
          break;
        }
      }
    }
  }

  // prediction of one bank (-1 means the base table)
  bool bankPredict(int b, uint64_t pc) const {
    if (b < 0) return base_.get(baseIndex(pc)) >= 2;
    return ctrs_.get(bankIndex(b, pc)) >= CTR_TAKEN;
  }

  // a just-allocated entry: counter still weak and not yet marked useful
  bool isNewEntry(int b, uint64_t pc) const {
    uint64_t i = bankIndex(b, pc);
    int64_t c = ctrs_.get(i);
    return (c == CTR_TAKEN - 1 || c == CTR_TAKEN) && useful_.get(i) == 0;
  }

  bool finalPredict(uint64_t pc, int provider, int altBank) const {
    if (provider < 0) return bankPredict(-1, pc);
    // a brand-new entry has not learned anything yet, so trust the alternative
    if (isNewEntry(provider, pc)) return bankPredict(altBank, pc);
    return bankPredict(provider, pc);
  }

 public:
  bool predict(uint64_t pc) override {
    int provider, altBank;
    findBanks(pc, provider, altBank);
    return finalPredict(pc, provider, altBank);
  }

  void update(uint64_t pc, bool taken) override {
    int provider, altBank;
    findBanks(pc, provider, altBank);
    bool guess = finalPredict(pc, provider, altBank);

    // 1. train whoever provided the prediction
    if (provider >= 0) {
      uint64_t i = bankIndex(provider, pc);
      bool provGuess = bankPredict(provider, pc);
      bool altGuess = bankPredict(altBank, pc);
      // useful bit: did this entry do better than the alternative?
      if (provGuess != altGuess) useful_.set(i, provGuess == taken ? 1 : 0);
      if (taken)
        ctrs_.inc(i);
      else
        ctrs_.dec(i);
    } else {
      uint64_t i = baseIndex(pc);
      if (taken)
        base_.inc(i);
      else
        base_.dec(i);
    }

    // 2. on a mispredict, give this branch an entry in a longer-history bank
    if (guess != taken && provider < int(NUM_BANKS) - 1) {
      bool allocated = false;
      for (unsigned b = provider + 1; b < NUM_BANKS && !allocated; ++b) {
        uint64_t i = bankIndex(b, pc);
        if (useful_.get(i) == 0) {
          tags_.set(i, bankTag(b, pc));
          ctrs_.set(i, taken ? CTR_TAKEN : CTR_TAKEN - 1);  // weak, towards outcome
          allocated = true;
        }
      }
      // every candidate was useful: clear them so a later mispredict can get in
      if (!allocated)
        for (unsigned b = provider + 1; b < NUM_BANKS; ++b) useful_.set(bankIndex(b, pc), 0);
    }

    // 3. history last, so all the indexes above used the same history as predict()
    history_.shiftIn(taken);
  }
};

REGISTER_PREDICTOR("mine", MyPredictor);