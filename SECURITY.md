# Security policy

## Supported versions

Only the latest release on the [releases page](https://github.com/animesh303/Bhahma/releases/latest) gets fixes. Bhahma follows Chromium stable: a Chromium security release is picked up within 7 days of it appearing (see [docs/releasing.md](docs/releasing.md)). Releases of older Chromium versions are not patched.

## Reporting a vulnerability

Report it privately through [GitHub private vulnerability reporting](https://github.com/animesh303/Bhahma/security/advisories/new). Do not open a public issue.

Please include the Bhahma and Chromium versions from `bhahma://about`, steps to reproduce, and what an attacker gains. You should get a first answer within 7 days.

If the problem is in Chromium itself and reproduces in stock Chromium or Chrome, report it to the [Chromium security team](https://www.chromium.org/Home/chromium-security/reporting-security-bugs/) as well; Bhahma picks up their fix with the next rebase.

## Scope notes

- **AWS mode** never stores credentials. It asks the AWS CLI (`aws configure export-credentials`) for them, keeps them in memory only and never writes them to disk or logs. A way to make Bhahma write, log or leak credentials is in scope.
- **Release files** are not code-signed yet. Check the download against `SHA256SUMS.txt` from the same release.
