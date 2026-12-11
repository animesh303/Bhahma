// Copyright 2026 The Bhahma Authors.
//
// COMPAT-T6 (COMPAT-R7): the build registers under Bhahma's own ProgIDs and
// app ID, so Windows' default-apps settings list Bhahma separately from Chrome
// and Chromium, and "Make default" takes Windows' interactive path (Windows
// 10+ do not allow a silent change). The registration itself is written by
// the installer (PKG-T2); that "Make default" opens Windows Settings and links
// then open in Bhahma is the manual check on the installed build.

#include <string>

#include "build/build_config.h"
#include "chrome/browser/shell_integration.h"
#include "chrome/install_static/install_util.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::compat {
namespace {

using DefaultBrowserCheckBrowserTest = InProcessBrowserTest;

IN_PROC_BROWSER_TEST_F(DefaultBrowserCheckBrowserTest, BrandedRegistration) {
  EXPECT_EQ(std::wstring(install_static::GetBrowserProgIdPrefix()),
            L"BhahmaHTM");
  EXPECT_EQ(std::wstring(install_static::GetPDFProgIdPrefix()), L"BhahmaPDF");
  EXPECT_EQ(std::wstring(install_static::GetBaseAppId()), L"Bhahma");
  EXPECT_EQ(install_static::GetBaseAppName(), L"Bhahma");
  EXPECT_EQ(std::wstring(install_static::GetBrowserProgIdDescription()),
            L"Bhahma HTML Document");
}

IN_PROC_BROWSER_TEST_F(DefaultBrowserCheckBrowserTest, CanBeMadeDefault) {
  // Settings' "Make default" is shown and opens Windows' default-apps page.
  EXPECT_TRUE(shell_integration::CanSetAsDefaultBrowser());
  EXPECT_EQ(shell_integration::GetDefaultBrowserSetPermission(),
            shell_integration::SET_DEFAULT_INTERACTIVE);
}

}  // namespace
}  // namespace bhahma::compat
