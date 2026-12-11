// Copyright 2026 The Bhahma Authors.
//
// Fuzzy matching for the command palette (NAV-R5). Pure C++20, no //base
// dependency, so it can be unit-tested standalone.

#ifndef BHAHMA_COMPONENTS_PALETTE_FUZZY_MATCH_H_
#define BHAHMA_COMPONENTS_PALETTE_FUZZY_MATCH_H_

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace bhahma::palette {

struct FuzzyMatchResult {
  // Higher is better. Only comparable between results for the same query.
  int score = 0;
  // Indices into the text of the matched characters, ascending, one per query
  // character. Used to highlight the match.
  std::vector<size_t> positions;
};

// Scores `text` against `query`. Every query character must appear in `text`
// in order (a subsequence); otherwise returns nullopt. Matching ignores ASCII
// case; other characters must match exactly.
//
// The best alignment is chosen. It rewards:
//   - a match at the start of the text (prefix),
//   - matches at word starts: after a space or one of -_./:\, or a lower-case
//     letter followed by an upper-case one,
//   - runs of consecutive matches,
// and penalises gaps between matched characters.
//
// An empty query matches everything with score 0 and no positions.
std::optional<FuzzyMatchResult> FuzzyMatch(std::u16string_view query,
                                           std::u16string_view text);

}  // namespace bhahma::palette

#endif  // BHAHMA_COMPONENTS_PALETTE_FUZZY_MATCH_H_
