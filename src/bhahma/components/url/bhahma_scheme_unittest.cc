// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/url/bhahma_scheme.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma {
namespace {

TEST(BhahmaSchemeTest, MapsPages) {
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://performance"),
            "chrome://bhahma-performance");
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma:performance"),
            "chrome://bhahma-performance");
  EXPECT_EQ(MapBhahmaSchemeToChrome("BHAHMA://Performance/"),
            "chrome://bhahma-performance/");
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://performance/sub?q=1#top"),
            "chrome://bhahma-performance/sub?q=1#top");
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://performance?q"),
            "chrome://bhahma-performance?q");
}

TEST(BhahmaSchemeTest, LeavesDirectLaunchUrlsAlone) {
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://https://example.com"),
            std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma:https://example.com"),
            std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://example.com"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://performance:80"), std::nullopt);
}

TEST(BhahmaSchemeTest, RejectsOtherInput) {
  EXPECT_EQ(MapBhahmaSchemeToChrome(""), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma:"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma:///performance"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("chrome://performance"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahmax://performance"), std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://user@performance"),
            std::nullopt);
  EXPECT_EQ(MapBhahmaSchemeToChrome("bhahma://perf_ormance"), std::nullopt);
}

}  // namespace
}  // namespace bhahma
