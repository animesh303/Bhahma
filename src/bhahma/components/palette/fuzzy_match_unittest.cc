// Copyright 2026 The Bhahma Authors.
//
// NAV-T5 proof: bhahma_unittests --gtest_filter=FuzzyMatch*

#include "bhahma/components/palette/fuzzy_match.h"

#include <chrono>
#include <string>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::palette {
namespace {

int Score(std::u16string_view query, std::u16string_view text) {
  std::optional<FuzzyMatchResult> result = FuzzyMatch(query, text);
  EXPECT_TRUE(result) << "no match";
  return result ? result->score : 0;
}

std::vector<size_t> Positions(std::u16string_view query,
                              std::u16string_view text) {
  std::optional<FuzzyMatchResult> result = FuzzyMatch(query, text);
  EXPECT_TRUE(result) << "no match";
  return result ? result->positions : std::vector<size_t>();
}

TEST(FuzzyMatchTest, EmptyQueryMatchesEverything) {
  std::optional<FuzzyMatchResult> result = FuzzyMatch(u"", u"New tab");
  ASSERT_TRUE(result);
  EXPECT_EQ(result->score, 0);
  EXPECT_TRUE(result->positions.empty());
  EXPECT_TRUE(FuzzyMatch(u"", u""));
}

TEST(FuzzyMatchTest, RejectsNonSubsequences) {
  EXPECT_FALSE(FuzzyMatch(u"x", u"New tab"));
  EXPECT_FALSE(FuzzyMatch(u"bat", u"tab"));  // Wrong order.
  EXPECT_FALSE(FuzzyMatch(u"tabs", u"tab"));  // Longer than the text.
  EXPECT_FALSE(FuzzyMatch(u"a", u""));
}

TEST(FuzzyMatchTest, IgnoresAsciiCaseOnly) {
  EXPECT_TRUE(FuzzyMatch(u"NEW", u"new tab"));
  EXPECT_TRUE(FuzzyMatch(u"new", u"NEW TAB"));
  EXPECT_TRUE(FuzzyMatch(u"é", u"café"));
  EXPECT_FALSE(FuzzyMatch(u"É", u"café"));  // No Unicode case folding.
}

TEST(FuzzyMatchTest, PositionsMarkTheMatchedCharacters) {
  EXPECT_EQ(Positions(u"nt", u"New Tab"), (std::vector<size_t>{0, 4}));
  EXPECT_EQ(Positions(u"tab", u"New Tab"), (std::vector<size_t>{4, 5, 6}));
  EXPECT_EQ(Positions(u"fb", u"foo_bar"), (std::vector<size_t>{0, 4}));
}

TEST(FuzzyMatchTest, PicksTheBestAlignmentNotTheFirst) {
  // A greedy scan would take the 't' in "Select"; the word start is better.
  EXPECT_EQ(Positions(u"st", u"Select text"), (std::vector<size_t>{0, 7}));
  // The run at the end beats letters scattered from the start.
  EXPECT_EQ(Positions(u"log", u"lambda: view logs"),
            (std::vector<size_t>{13, 14, 15}));
}

TEST(FuzzyMatchTest, PrefixBeatsWordStart) {
  EXPECT_GT(Score(u"hist", u"History"), Score(u"hist", u"Show history"));
}

TEST(FuzzyMatchTest, WordStartBeatsMidWord) {
  EXPECT_GT(Score(u"tab", u"New tab"), Score(u"tab", u"Unstable"));
  EXPECT_GT(Score(u"dt", u"Developer tools"), Score(u"dt", u"Edit"));
}

TEST(FuzzyMatchTest, CamelCaseCountsAsWordStart) {
  EXPECT_EQ(Positions(u"gc", u"getConsole"), (std::vector<size_t>{0, 3}));
  EXPECT_GT(Score(u"c", u"getConsole"), Score(u"c", u"rescue"));
}

TEST(FuzzyMatchTest, ConsecutiveBeatsScattered) {
  EXPECT_GT(Score(u"set", u"Settings"), Score(u"set", u"Select text"));
}

TEST(FuzzyMatchTest, ShorterGapsScoreHigher) {
  EXPECT_GT(Score(u"ab", u"a_xb"), Score(u"ab", u"a_xxxxb"));
}

TEST(FuzzyMatchTest, ExactMatchScoresHighest) {
  const int exact = Score(u"bookmarks", u"Bookmarks");
  EXPECT_GT(exact, Score(u"bookmarks", u"Show all bookmarks"));
  EXPECT_GT(exact, Score(u"bookmarks", u"Bookmark manager settings"));
}

// NAV-T5: scoring 10k palette entries takes under 50 ms. Timing is only
// meaningful in optimised builds.
TEST(FuzzyMatchTest, TenThousandEntriesUnder50Ms) {
  std::vector<std::u16string> entries;
  entries.reserve(10000);
  const std::u16string words[] = {u"Inbox",     u"Pull request", u"lambda",
                                  u"CloudWatch", u"Dashboard",   u"Settings",
                                  u"Billing",   u"docs",         u"README"};
  for (int i = 0; i < 10000; ++i) {
    std::u16string entry = words[i % 9] + u" - " + words[(i * 7) % 9] +
                           u" | example.com/path/" +
                           std::u16string(1, static_cast<char16_t>(u'a' + i % 26));
    entries.push_back(std::move(entry));
  }

  const auto start = std::chrono::steady_clock::now();
  int matches = 0;
  for (const std::u16string& entry : entries) {
    if (FuzzyMatch(u"dash ex", entry)) {
      ++matches;
    }
  }
  const auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_GT(matches, 0);
#if defined(NDEBUG)
  EXPECT_LT(elapsed, std::chrono::milliseconds(50));
#endif
}

}  // namespace
}  // namespace bhahma::palette
