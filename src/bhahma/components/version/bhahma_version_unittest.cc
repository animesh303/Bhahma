// Copyright 2026 The Bhahma Authors.
//
// PKG-T1: the version scheme (PKG-R3).

#include "bhahma/components/version/bhahma_version.h"

#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma {
namespace {

TEST(BhahmaVersionTest, SchemeFollowsChromium) {
  const std::string bhahma(BhahmaVersion());
  const std::string chromium(ChromiumVersion());
  // Same major.minor as the Chromium tag.
  const std::string major_minor = chromium.substr(0, chromium.find('.', 4));
  EXPECT_EQ(bhahma.rfind(major_minor + ".", 0), 0u) << bhahma;
  EXPECT_EQ(chromium, "160.0.8195.19");
  EXPECT_TRUE(CompareVersions(bhahma, bhahma).has_value());
}

// PKG-R9: the build wrote this release into chrome/VERSION's PATCH, so the
// installer version rises with every Bhahma release.
TEST(BhahmaVersionTest, InstallerVersionCarriesRelease) {
  EXPECT_TRUE(InstallerVersionMatchesRelease());
}

TEST(BhahmaVersionTest, ComparesVersions) {
  EXPECT_EQ(CompareVersions("160.0.1.0", "160.0.1.0"), 0);
  EXPECT_EQ(CompareVersions("160.0.1.0", "160.0.2.0"), -1);
  EXPECT_EQ(CompareVersions("161.0.1.0", "160.0.9.9"), 1);
  EXPECT_EQ(CompareVersions("160.0.1", "160.0.1.0"), 0);
  EXPECT_EQ(CompareVersions("160.0.10.0", "160.0.9.0"), 1);
  EXPECT_FALSE(CompareVersions("160.0.x.0", "160.0.1.0"));
  EXPECT_FALSE(CompareVersions("", "1"));
  EXPECT_FALSE(CompareVersions("1.2.3.4.5", "1"));
  EXPECT_FALSE(CompareVersions("1..2", "1"));
}

}  // namespace
}  // namespace bhahma
