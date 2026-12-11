// Copyright 2026 The Bhahma Authors.
//
// Bhahma ships without Google API keys (constraint C4), so the upstream
// "Google API keys are missing" startup infobar would show on every launch.
// Hook patch 0004 asks this function before showing it (COMPAT-T2, COMPAT-R5).

#ifndef BHAHMA_BROWSER_COMPAT_GOOGLE_API_KEYS_H_
#define BHAHMA_BROWSER_COMPAT_GOOGLE_API_KEYS_H_

namespace bhahma::compat {

// Always false in Bhahma builds.
bool ShouldShowMissingGoogleApiKeysInfoBar();

}  // namespace bhahma::compat

#endif  // BHAHMA_BROWSER_COMPAT_GOOGLE_API_KEYS_H_
