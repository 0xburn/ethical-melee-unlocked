// Fuzzing the Stage Builder stage transfer (port/runtime/hle/sb_stage_wire.h): the peer message decoder, the host's
// offer assembly from the game, its chunked reads, and the agreement with several peers. Every byte here can come from an online opponent (messages)
// or from the game (commands). Built with AddressSanitizer and UndefinedBehaviorSanitizer in stagebuilder.yml; any
// memory error or undefined behaviour aborts.
//
// usage: sb_stage_wire_fuzz [seed] [iterations]
#include "sb_stage_wire.h"

#include <cstdio>
#include <cstdlib>

static uint64_t rng;
static uint32_t rnd() {
  rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
  return (uint32_t)(rng >> 16);
}
static uint32_t rndn(uint32_t n) { return n ? rnd() % n : 0u; }

static void fail(const char* what, long i) {
  std::fprintf(stderr, "iteration %ld: %s\n", i, what);
  std::abort();
}

static void put32(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back((uint8_t)(x >> 24)); v.push_back((uint8_t)(x >> 16)); v.push_back((uint8_t)(x >> 8)); v.push_back((uint8_t)x);
}

// A plausible-or-hostile 32-bit field: small, near a limit, or anything.
static uint32_t field32(uint32_t near) {
  switch (rndn(5)) {
    case 0: return near;
    case 1: return near + rndn(3) - 1u;
    case 2: return 0xFFFFFFFFu - rndn(4);
    case 3: return rndn(2 * sb_stage::kMaxBytes);
    default: return rnd() << 16 ^ rnd();
  }
}

int main(int argc, char** argv) {
  rng = (argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1u) * 0x9E3779B97F4A7C15ull + 1u;
  const long iters = argc > 2 ? std::strtol(argv[2], nullptr, 10) : 200000;
  long decoded = 0, assembled = 0;
  sb_stage::Message m;
  for (long i = 0; i < iters; ++i) {
    // 1. A peer's message: a real one mutated, or noise behind a valid header.
    {
      uint8_t key[sb_stage::kKeyBytes];
      for (auto& b : key) b = (uint8_t)rnd();
      std::vector<uint8_t> body(rndn(50) == 0 ? sb_stage::kMaxBytes - 1 + rndn(3) : rndn(300), (uint8_t)rnd());
      const uint8_t kinds[] = {sb_stage::kRequest, sb_stage::kData, sb_stage::kNone, sb_stage::kPropose,
                               sb_stage::kHave, sb_stage::kMissing, sb_stage::kPlay, sb_stage::kPlain};
      auto msg = sb_stage::encode(kinds[rndn(8)], key, body.data(), body.size());
      for (uint32_t r = rndn(4); r-- && !msg.empty();) {
        const uint32_t op = rndn(4), at = rndn((uint32_t)msg.size());
        if (op == 0) msg[at] ^= (uint8_t)(1u << rndn(8));
        else if (op == 1 && at + 4 <= msg.size()) { uint32_t v = field32((uint32_t)body.size()); for (int k = 0; k < 4; ++k) msg[at + k] = (uint8_t)(v >> (24 - 8 * k)); }
        else if (op == 2) msg.resize(at);
        else msg.push_back((uint8_t)rnd());
      }
      if (sb_stage::decode(msg.data(), msg.size(), &m)) {
        ++decoded;
        if (m.bytes.size() > sb_stage::kMaxBytes) fail("decoded a stage over kMaxBytes", i);
        if (m.kind == sb_stage::kData && m.bytes.empty()) fail("decoded an empty stage", i);
        if (m.kind != sb_stage::kData && !m.bytes.empty()) fail("bytes on a request or refusal", i);
        // Whatever a peer sends, at any index or port, the agreement stays inside its peers and its answers add up.
        static sb_stage::Agreement agreement;
        if (rndn(64) == 0) agreement.reset();
        (void)agreement.receive((int)rndn(sb_stage::kPeersMax + 2) - 1, (int)rndn(8), m);
        uint8_t heard[sb_stage::kKeyBytes];
        const int count = (int)rndn(sb_stage::kPeersMax + 3) - 1;
        const int who = agreement.proposal(count, heard);
        if (who >= sb_stage::kPeersMax || (who >= 0 && who >= count)) fail("proposal from outside the peers", i);
        int answered = 0, have = 0, missing = 0;
        agreement.tally(count, m.key, &answered, &have, &missing);
        if (have + missing > answered || answered > sb_stage::kPeersMax || answered < 0) fail("tally does not add up", i);
        const uint8_t d = agreement.decision(count, (int)rndn(8), m.key);
        if (d != 0 && d != sb_stage::kPlay && d != sb_stage::kPlain) fail("decision is not play or plain", i);
      }
      if (!msg.empty()) {  // a slice of it, always inside the buffer
        const uint32_t at = rndn((uint32_t)msg.size());
        (void)sb_stage::decode(msg.data() + at, rndn((uint32_t)msg.size() - at + 1), &m);
      }
    }
    // 2. The game's offer, in parts: a correct sequence with faults mixed in.
    {
      sb_stage::Offer offer;
      std::vector<uint8_t> want(rndn(50) == 0 ? sb_stage::kMaxBytes - rndn(2) : 1 + rndn(4 * sb_stage::kChunk));
      for (auto& b : want) b = (uint8_t)rnd();
      std::vector<uint8_t> begin(sb_stage::kKeyBytes, 7);
      put32(begin, rndn(4) ? (uint32_t)want.size() : field32((uint32_t)want.size()));
      if (rndn(8) == 0) begin.resize(rndn((uint32_t)begin.size() + 2), 1);
      const bool began = offer.begin(begin.data(), begin.size());
      if (offer.total > sb_stage::kMaxBytes) fail("offer total over kMaxBytes", i);
      size_t sent = 0;
      for (int step = 0; step < 64 && sent < want.size(); ++step) {
        std::vector<uint8_t> part;
        const size_t len = rndn(8) == 0 ? rndn(sb_stage::kChunk + 8) : std::min<size_t>(sb_stage::kChunk, want.size() - sent);
        put32(part, rndn(6) == 0 ? field32((uint32_t)sent) : (uint32_t)sent);
        for (size_t k = 0; k < len; ++k) part.push_back(sent + k < want.size() ? want[sent + k] : (uint8_t)rnd());
        if (offer.part(part.data(), part.size())) sent = offer.bytes.size();
        if (offer.bytes.size() > offer.total) fail("offer grew past its announced size", i);
      }
      (void)offer.part(nullptr, 0);
      if (offer.complete()) {
        ++assembled;
        if (began && offer.total == want.size() && offer.bytes != std::vector<uint8_t>(want.begin(), want.begin() + offer.total))
          fail("assembled offer differs from what was sent in order", i);
      }
    }
    // 3. Reads of the stage that arrived, at any offset.
    {
      std::vector<uint8_t> got(rndn(50) == 0 ? sb_stage::kMaxBytes : rndn(4 * sb_stage::kChunk), 0x5A), out;
      std::vector<uint8_t> req;
      put32(req, field32((uint32_t)(got.empty() ? 0 : rndn((uint32_t)got.size() + 1))));
      if (rndn(10) == 0) req.resize(rndn(8), 0);
      if (sb_stage::read_chunk(got, req.data(), req.size(), out) && out.size() > sb_stage::kChunk) fail("read over kChunk", i);
    }
  }
  std::printf("sb stage wire fuzz: %ld iterations, %ld decoded, %ld offers assembled\n", iters, decoded, assembled);
  return 0;
}
