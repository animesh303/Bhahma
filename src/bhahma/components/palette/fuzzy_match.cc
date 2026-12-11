// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/palette/fuzzy_match.h"

#include <limits>
#include <vector>

namespace bhahma::palette {
namespace {

// Scores per matched character. A match is worth kMatch plus any bonus for
// where it lands; a gap between two matched characters costs kGapOpen plus
// kGapExtend for each skipped character after the first.
constexpr int kMatch = 16;
constexpr int kWordStart = 8;
constexpr int kPrefix = 8;  // On top of kWordStart for the text's first char.
constexpr int kConsecutive = 8;
constexpr int kGapOpen = 3;
constexpr int kGapExtend = 1;

constexpr int kNone = std::numeric_limits<int>::min() / 2;

char16_t FoldCase(char16_t c) {
  return (c >= u'A' && c <= u'Z') ? static_cast<char16_t>(c - u'A' + u'a') : c;
}

bool IsLower(char16_t c) {
  return c >= u'a' && c <= u'z';
}

bool IsUpper(char16_t c) {
  return c >= u'A' && c <= u'Z';
}

bool IsSeparator(char16_t c) {
  switch (c) {
    case u' ':
    case u'-':
    case u'_':
    case u'.':
    case u'/':
    case u':':
    case u'\\':
      return true;
    default:
      return false;
  }
}

int PositionBonus(std::u16string_view text, size_t j) {
  if (j == 0) {
    return kWordStart + kPrefix;
  }
  const char16_t prev = text[j - 1];
  if (IsSeparator(prev) || (IsLower(prev) && IsUpper(text[j]))) {
    return kWordStart;
  }
  return 0;
}

}  // namespace

std::optional<FuzzyMatchResult> FuzzyMatch(std::u16string_view query,
                                           std::u16string_view text) {
  const size_t m = query.size();
  const size_t n = text.size();
  if (m == 0) {
    return FuzzyMatchResult();
  }
  if (m > n) {
    return std::nullopt;
  }

  // Each query character i can only match within [first[i], last[i]]: the
  // earliest position a forward greedy scan reaches and the latest a backward
  // one reaches. The forward scan also rejects non-subsequences cheaply, which
  // is the common case when filtering a long list.
  std::vector<size_t> first(m);
  std::vector<size_t> last(m);
  for (size_t i = 0, j = 0; i < m; ++i, ++j) {
    const char16_t q = FoldCase(query[i]);
    while (j < n && FoldCase(text[j]) != q) {
      ++j;
    }
    if (j == n) {
      return std::nullopt;
    }
    first[i] = j;
  }
  for (size_t i = m, j = n; i-- > 0;) {
    const char16_t q = FoldCase(query[i]);
    do {
      --j;
    } while (FoldCase(text[j]) != q);
    last[i] = j;
  }

  // score[i * n + j]: best score with query[0..i] matched and query[i] at
  // text[j]; from[i * n + j]: where query[i - 1] was matched for that score.
  std::vector<int> score(m * n, kNone);
  std::vector<size_t> from(m * n, 0);

  for (size_t j = first[0]; j <= last[0]; ++j) {
    if (FoldCase(text[j]) == FoldCase(query[0])) {
      score[j] = kMatch + PositionBonus(text, j);
    }
  }

  for (size_t i = 1; i < m; ++i) {
    const char16_t q = FoldCase(query[i]);
    const int* prev = &score[(i - 1) * n];
    int* row = &score[i * n];
    size_t* row_from = &from[i * n];

    // Best previous-row score reachable through a gap of one or more skipped
    // characters, and the column it came from.
    int gap = kNone;
    size_t gap_from = 0;
    for (size_t j = first[i - 1] + 1; j <= last[i]; ++j) {
      if (j >= 2) {
        if (gap != kNone) {
          gap -= kGapExtend;
        }
        if (prev[j - 2] != kNone && prev[j - 2] - kGapOpen > gap) {
          gap = prev[j - 2] - kGapOpen;
          gap_from = j - 2;
        }
      }
      if (j < first[i] || FoldCase(text[j]) != q) {
        continue;
      }
      int best = kNone;
      size_t best_from = 0;
      if (prev[j - 1] != kNone) {
        best = prev[j - 1] + kConsecutive;
        best_from = j - 1;
      }
      if (gap > best) {
        best = gap;
        best_from = gap_from;
      }
      if (best != kNone) {
        row[j] = best + kMatch + PositionBonus(text, j);
        row_from[j] = best_from;
      }
    }
  }

  const int* final_row = &score[(m - 1) * n];
  size_t end = first[m - 1];
  for (size_t j = first[m - 1]; j <= last[m - 1]; ++j) {
    if (final_row[j] > final_row[end]) {
      end = j;
    }
  }
  if (final_row[end] == kNone) {
    return std::nullopt;  // Not reachable: the greedy scan found a match.
  }

  FuzzyMatchResult result;
  result.score = final_row[end];
  result.positions.resize(m);
  for (size_t i = m, j = end; i-- > 0;) {
    result.positions[i] = j;
    j = from[i * n + j];
  }
  return result;
}

}  // namespace bhahma::palette
