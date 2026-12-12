// Copyright 2026 The Bhahma Authors.
//
// A stand-in for the AWS CLI in AwsCliRunner tests, built as fake_aws/aws.exe.
//   aws echo ARGS...     prints each argument on its own line, exits 0
//   aws fail CODE MSG    prints MSG to stderr, exits CODE
//   aws sleep SECONDS    sleeps, then exits 0
//   aws flood BYTES      prints BYTES 'x' characters
//   aws both             prints "out" to stdout and "err" to stderr
// Side panel modes (PANEL-T2 to PANEL-T7):
//   aws --version        prints "aws-cli/<FAKE_AWS_VERSION or 2.17.0> ..."
//   aws env NAME...      prints NAME=value for each variable ("" if unset)
//   aws logs describe-log-groups ...   canned JSON with three log groups
//   aws logs tail GROUP ...            prints "<n> GROUP line <n>" every
//                                      FAKE_AWS_TAIL_MS (default 100) ms
//                                      until killed
//   aws ce get-cost-and-usage ...      canned JSON (FAKE_AWS_CE=denied: an
//   aws ce get-cost-forecast ...       AccessDeniedException, exit 254)
// If FAKE_AWS_PID_FILE is set, every run appends "<pid> <args...>" to it, so
// tests can count runs and check that processes were killed.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include <windows.h>

namespace {

std::string GetEnv(const char* name) {
  char buffer[4096];
  const DWORD length = ::GetEnvironmentVariableA(name, buffer, sizeof(buffer));
  if (length == 0 || length >= sizeof(buffer)) {
    return std::string();
  }
  return std::string(buffer, length);
}

void RecordRun(int argc, char** argv) {
  const std::string path = GetEnv("FAKE_AWS_PID_FILE");
  if (path.empty()) {
    return;
  }
  FILE* file = std::fopen(path.c_str(), "a");
  if (!file) {
    return;
  }
  std::fprintf(file, "%lu", ::GetCurrentProcessId());
  for (int i = 1; i < argc; ++i) {
    std::fprintf(file, " %s", argv[i]);
  }
  std::fputs("\n", file);
  std::fclose(file);
}

bool HasArg(int argc, char** argv, const char* arg) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], arg) == 0) {
      return true;
    }
  }
  return false;
}

constexpr char kLogGroupsJson[] = R"({
    "logGroups": [
        {"logGroupName": "/aws/lambda/orders", "storedBytes": 10},
        {"logGroupName": "/aws/lambda/payments", "storedBytes": 20},
        {"logGroupName": "/ecs/web", "storedBytes": 30}
    ]
})";

constexpr char kCostAndUsageJson[] = R"({
    "GroupDefinitions": [{"Type": "DIMENSION", "Key": "SERVICE"}],
    "ResultsByTime": [{
        "TimePeriod": {"Start": "2026-12-01", "End": "2026-12-13"},
        "Total": {},
        "Groups": [
            {"Keys": ["Amazon Elastic Compute Cloud - Compute"], "Metrics": {"UnblendedCost": {"Amount": "120.5", "Unit": "USD"}}},
            {"Keys": ["Amazon Simple Storage Service"], "Metrics": {"UnblendedCost": {"Amount": "30.25", "Unit": "USD"}}},
            {"Keys": ["AWS Lambda"], "Metrics": {"UnblendedCost": {"Amount": "4", "Unit": "USD"}}},
            {"Keys": ["Amazon CloudWatch"], "Metrics": {"UnblendedCost": {"Amount": "3", "Unit": "USD"}}},
            {"Keys": ["Amazon Relational Database Service"], "Metrics": {"UnblendedCost": {"Amount": "50", "Unit": "USD"}}},
            {"Keys": ["AWS Key Management Service"], "Metrics": {"UnblendedCost": {"Amount": "1", "Unit": "USD"}}},
            {"Keys": ["Tax"], "Metrics": {"UnblendedCost": {"Amount": "0.25", "Unit": "USD"}}}
        ],
        "Estimated": true
    }]
})";

constexpr char kCostForecastJson[] = R"({
    "Total": {"Amount": "191.0", "Unit": "USD"},
    "ForecastResultsByTime": []
})";

constexpr char kAccessDenied[] =
    "\nAn error occurred (AccessDeniedException) when calling the "
    "GetCostAndUsage operation: User: arn:aws:sts::111111111111:assumed-role/"
    "ReadOnly/me is not authorized to perform: ce:GetCostAndUsage on resource: "
    "arn:aws:ce:us-east-1:111111111111:/GetCostAndUsage\n";

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fputs("usage: aws COMMAND ...\n", stderr);
    return 2;
  }
  RecordRun(argc, argv);
  const std::string command = argv[1];
  if (command == "--version") {
    std::string version = GetEnv("FAKE_AWS_VERSION");
    if (version.empty()) {
      version = "2.17.0";
    }
    std::printf("aws-cli/%s Python/3.12.6 Windows/11 exe/AMD64\n",
                version.c_str());
    return 0;
  }
  // CONT-R2 AC5. `configure list-profiles` prints FAKE_AWS_PROFILES
  // (comma-separated), one name per line, as the real CLI does.
  if (command == "configure" && argc >= 3 &&
      std::strcmp(argv[2], "list-profiles") == 0) {
    const std::string names = GetEnv("FAKE_AWS_PROFILES");
    size_t start = 0;
    while (start < names.size()) {
      size_t end = names.find(',', start);
      if (end == std::string::npos) {
        end = names.size();
      }
      std::printf("%s\n", names.substr(start, end - start).c_str());
      start = end + 1;
    }
    return 0;
  }
  // CONT-T8. `configure export-credentials --profile P --format process`
  // prints fake temporary credentials. If FAKE_AWS_SSO_MARKER names a file
  // that does not exist, it fails like an expired SSO session until
  // `sso login --profile P` creates that file. FAKE_AWS_CREDS=static prints
  // long-term keys (no session token).
  if (command == "configure" && argc >= 3 &&
      std::strcmp(argv[2], "export-credentials") == 0) {
    const std::string marker = GetEnv("FAKE_AWS_SSO_MARKER");
    if (!marker.empty()) {
      if (FILE* f = std::fopen(marker.c_str(), "r")) {
        std::fclose(f);
      } else {
        std::fputs(
            "\nError when retrieving token from sso: Token has expired and "
            "refresh failed\n",
            stderr);
        return 255;
      }
    }
    std::string profile = "default";
    for (int i = 2; i + 1 < argc; ++i) {
      if (std::strcmp(argv[i], "--profile") == 0) {
        profile = argv[i + 1];
      }
    }
    if (GetEnv("FAKE_AWS_CREDS") == "static") {
      std::printf(
          "{\"Version\": 1, \"AccessKeyId\": \"AKIAFAKE\", "
          "\"SecretAccessKey\": \"fake-secret-%s\"}\n",
          profile.c_str());
      return 0;
    }
    std::printf(
        "{\"Version\": 1, \"AccessKeyId\": \"ASIAFAKE\", "
        "\"SecretAccessKey\": \"fake-secret-%s\", "
        "\"SessionToken\": \"fake-token-%s\", "
        "\"Expiration\": \"2099-01-01T00:00:00+00:00\"}\n",
        profile.c_str(), profile.c_str());
    return 0;
  }
  if (command == "sso" && argc >= 3 && std::strcmp(argv[2], "login") == 0) {
    const std::string marker = GetEnv("FAKE_AWS_SSO_MARKER");
    if (!marker.empty()) {
      if (FILE* f = std::fopen(marker.c_str(), "w")) {
        std::fclose(f);
      }
    }
    std::puts("Successfully logged into Start URL: https://example.invalid");
    return 0;
  }
  if (command == "env") {
    for (int i = 2; i < argc; ++i) {
      std::printf("%s=%s\n", argv[i], GetEnv(argv[i]).c_str());
    }
    return 0;
  }
  if (command == "logs" && argc >= 3 &&
      std::strcmp(argv[2], "describe-log-groups") == 0) {
    std::puts(kLogGroupsJson);
    return 0;
  }
  if (command == "logs" && argc >= 4 && std::strcmp(argv[2], "tail") == 0) {
    const std::string interval = GetEnv("FAKE_AWS_TAIL_MS");
    const int ms = interval.empty() ? 100 : std::atoi(interval.c_str());
    const bool follow = HasArg(argc, argv, "--follow");
    for (long n = 1;; ++n) {
      std::printf("%ld %s line %ld\n", n, argv[3], n);
      std::fflush(stdout);
      if (!follow && n >= 5) {
        return 0;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }
  }
  if (command == "ce" && argc >= 3) {
    if (GetEnv("FAKE_AWS_CE") == "denied") {
      std::fputs(kAccessDenied, stderr);
      return 254;
    }
    if (std::strcmp(argv[2], "get-cost-and-usage") == 0) {
      std::puts(kCostAndUsageJson);
      return 0;
    }
    if (std::strcmp(argv[2], "get-cost-forecast") == 0) {
      std::puts(kCostForecastJson);
      return 0;
    }
  }
  if (command == "echo") {
    for (int i = 2; i < argc; ++i) {
      std::printf("%s\n", argv[i]);
    }
    return 0;
  }
  if (command == "fail" && argc >= 4) {
    std::fprintf(stderr, "%s\n", argv[3]);
    return std::atoi(argv[2]);
  }
  if (command == "sleep" && argc >= 3) {
    std::this_thread::sleep_for(std::chrono::seconds(std::atoi(argv[2])));
    return 0;
  }
  if (command == "flood" && argc >= 3) {
    const long bytes = std::atol(argv[2]);
    std::string chunk(4096, 'x');
    for (long written = 0; written < bytes; written += 4096) {
      std::fwrite(chunk.data(), 1,
                  static_cast<size_t>(bytes - written < 4096 ? bytes - written
                                                             : 4096),
                  stdout);
    }
    return 0;
  }
  if (command == "both") {
    std::fputs("out\n", stdout);
    std::fflush(stdout);
    std::fputs("err\n", stderr);
    return 0;
  }
  std::fprintf(stderr, "unknown command %s\n", command.c_str());
  return 2;
}
