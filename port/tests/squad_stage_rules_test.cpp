// SPDX-License-Identifier: GPL-2.0-or-later
#include "squad_stage_rules.h"
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; } } while (0)

int main() {
  using namespace squad_stage_rules;
  const std::string digest(64, 'a');
  const auto expanded = tag_digest(digest, true);
  const auto retail = tag_digest(digest, false);
  CHECK(expanded.size() == 64 && retail.size() == 64 && expanded != retail);
  CHECK(expanded.substr(1) == digest.substr(1) && retail.substr(1) == digest.substr(1));
  CHECK(from_budget(expanded) == 1 && from_budget(retail) == 0);
  CHECK(from_budget(digest) == -1 && from_budget("e123") == -1);
  CHECK(tag_digest(std::string(64, 'Z'), true).empty());

  enabled.store(false);
  online_match.store(from_budget(expanded));
  CHECK(effective());
  enabled.store(true);
  online_match.store(from_budget(retail));
  CHECK(!effective());
  online_match.store(-1);
  CHECK(effective() == configured());
  CHECK(!kBudgetDomain.empty());
  return 0;
}
