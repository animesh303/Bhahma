// Copyright 2026 The Bhahma Authors.
//
// CONT-T5: AwsCliRunner against fake_aws/aws.exe (test/fake_aws.cc).

#include "bhahma/browser/aws/aws_cli_runner.h"

#include <string>
#include <vector>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/callback_helpers.h"
#include "base/path_service.h"
#include "base/run_loop.h"
#include "base/strings/string_split.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

class AwsCliRunnerTest : public testing::Test {
 protected:
  void SetUp() override {
#if !BUILDFLAG(IS_WIN)
    GTEST_SKIP() << "The runner is Windows-only for now.";
#endif
    base::FilePath exe_dir;
    ASSERT_TRUE(base::PathService::Get(base::DIR_EXE, &exe_dir));
    fake_aws_ = exe_dir.AppendASCII("fake_aws").AppendASCII("aws.exe");
    ASSERT_TRUE(base::PathExists(fake_aws_)) << fake_aws_;
    // In component builds fake_aws/aws.exe needs the DLLs next to the test
    // binary; the child inherits PATH, which the DLL loader searches.
    std::unique_ptr<base::Environment> env = base::Environment::Create();
    const std::string path = env->GetVar("PATH").value_or("");
    if (path.find(exe_dir.AsUTF8Unsafe()) == std::string::npos) {
      env->SetVar("PATH", exe_dir.AsUTF8Unsafe() + ";" + path);
    }
  }

  struct Output {
    std::string out;
    std::string err;
    AwsCliRunner::Result result;
  };

  Output RunAndWait(std::vector<std::string> args,
                    AwsCliRunner::Options options = {}) {
    Output output;
    base::RunLoop loop;
    AwsCliRunner runner(fake_aws_);
    std::unique_ptr<AwsCliRunner::Job> job = runner.Run(
        std::move(args), options,
        base::BindRepeating(
            [](Output* output, AwsCliRunner::Stream stream, std::string chunk) {
              (stream == AwsCliRunner::Stream::kStdout ? output->out
                                                       : output->err) += chunk;
            },
            &output),
        base::BindOnce(
            [](Output* output, base::OnceClosure quit,
               AwsCliRunner::Result result) {
              output->result = result;
              std::move(quit).Run();
            },
            &output, loop.QuitClosure()));
    loop.Run();
    return output;
  }

  static std::vector<std::string> Lines(const std::string& text) {
    return base::SplitString(text, "\r\n", base::KEEP_WHITESPACE,
                             base::SPLIT_WANT_NONEMPTY);
  }

  base::test::TaskEnvironment task_environment_;
  base::FilePath fake_aws_;
};

// Arguments reach the process exactly, and shell syntax stays literal.
TEST_F(AwsCliRunnerTest, PassesArgvUnchanged) {
  const std::vector<std::string> args = {
      "--profile", "prod admin", "say \"hi\"", "a\\b\\", "x & del y",
      "| more",    "%PATH%",     "--query=Reservations[0]"};
  std::vector<std::string> argv = {"echo"};
  argv.insert(argv.end(), args.begin(), args.end());
  const int launches = AwsCliRunner::launch_count_for_testing();
  Output output = RunAndWait(argv);
  EXPECT_TRUE(output.result.launched);
  EXPECT_EQ(output.result.exit_code, 0);
  EXPECT_EQ(Lines(output.out), args);
  EXPECT_EQ(output.err, "");
  EXPECT_EQ(AwsCliRunner::launch_count_for_testing(), launches + 1);
}

TEST_F(AwsCliRunnerTest, SeparatesStderrAndExitCode) {
  Output output = RunAndWait({"fail", "3", "ExpiredToken"});
  EXPECT_EQ(output.result.exit_code, 3);
  EXPECT_EQ(output.out, "");
  EXPECT_EQ(Lines(output.err), std::vector<std::string>({"ExpiredToken"}));

  output = RunAndWait({"both"});
  EXPECT_EQ(Lines(output.out), std::vector<std::string>({"out"}));
  EXPECT_EQ(Lines(output.err), std::vector<std::string>({"err"}));
}

TEST_F(AwsCliRunnerTest, TimeoutKills) {
  AwsCliRunner::Options options;
  options.timeout = base::Milliseconds(500);
  const base::TimeTicks start = base::TimeTicks::Now();
  Output output = RunAndWait({"sleep", "30"}, options);
  EXPECT_TRUE(output.result.timed_out);
  EXPECT_NE(output.result.exit_code, 0);
  EXPECT_LT(base::TimeTicks::Now() - start, base::Seconds(15));
}

TEST_F(AwsCliRunnerTest, CancelKills) {
  base::RunLoop loop;
  AwsCliRunner runner(fake_aws_);
  AwsCliRunner::Result result;
  std::unique_ptr<AwsCliRunner::Job> job = runner.Run(
      {"sleep", "30"}, {}, base::DoNothing(),
      base::BindOnce(
          [](AwsCliRunner::Result* out, base::OnceClosure quit,
             AwsCliRunner::Result result) {
            *out = result;
            std::move(quit).Run();
          },
          &result, loop.QuitClosure()));
  ASSERT_TRUE(job);
  const base::TimeTicks start = base::TimeTicks::Now();
  // Give it time to start, so the kill path (not the before-launch path) runs.
  base::PlatformThread::Sleep(base::Milliseconds(300));
  job->Cancel();
  loop.Run();
  EXPECT_TRUE(result.cancelled);
  EXPECT_FALSE(result.timed_out);
  EXPECT_LT(base::TimeTicks::Now() - start, base::Seconds(15));
}

// Destroying the job kills the process and drops the callbacks.
TEST_F(AwsCliRunnerTest, DestroyingJobKills) {
  AwsCliRunner runner(fake_aws_);
  bool done = false;
  std::unique_ptr<AwsCliRunner::Job> job = runner.Run(
      {"sleep", "30"}, {}, base::DoNothing(),
      base::BindOnce([](bool* done, AwsCliRunner::Result) { *done = true; },
                     &done));
  base::PlatformThread::Sleep(base::Milliseconds(300));
  job.reset();
  task_environment_.RunUntilIdle();
  EXPECT_FALSE(done);
}

TEST_F(AwsCliRunnerTest, TruncatesOutput) {
  AwsCliRunner::Options options;
  options.max_output_bytes = 10000;
  Output output = RunAndWait({"flood", "100000"}, options);
  EXPECT_TRUE(output.result.truncated);
  EXPECT_EQ(output.out.size(), 10000u);
  EXPECT_EQ(output.result.exit_code, 0);
}

// Only aws.exe runs.
TEST_F(AwsCliRunnerTest, RejectsOtherExecutables) {
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  const base::FilePath other = dir.GetPath().AppendASCII("cmd.exe");
  ASSERT_TRUE(base::CopyFile(fake_aws_, other));
  const int launches = AwsCliRunner::launch_count_for_testing();

  base::RunLoop loop;
  AwsCliRunner runner(other);
  AwsCliRunner::Result result;
  result.launched = true;
  std::unique_ptr<AwsCliRunner::Job> job = runner.Run(
      {"echo", "x"}, {}, base::DoNothing(),
      base::BindOnce(
          [](AwsCliRunner::Result* out, base::OnceClosure quit,
             AwsCliRunner::Result result) {
            *out = result;
            std::move(quit).Run();
          },
          &result, loop.QuitClosure()));
  loop.Run();
  EXPECT_FALSE(job);
  EXPECT_FALSE(result.launched);
  EXPECT_EQ(AwsCliRunner::launch_count_for_testing(), launches);
}

// PATH lists: missing folders skipped, quoted and trailing-slash entries
// accepted, the first folder with aws.exe wins, other names ignored.
TEST_F(AwsCliRunnerTest, FindsAwsInPathList) {
  base::ScopedTempDir dir;
  ASSERT_TRUE(dir.CreateUniqueTempDir());
  const base::FilePath first = dir.GetPath().AppendASCII("first");
  const base::FilePath second = dir.GetPath().AppendASCII("second");
  const base::FilePath other = dir.GetPath().AppendASCII("other");
  for (const base::FilePath& d : {first, second, other}) {
    ASSERT_TRUE(base::CreateDirectory(d));
  }
  ASSERT_TRUE(base::CopyFile(fake_aws_, first.AppendASCII("aws.exe")));
  ASSERT_TRUE(base::CopyFile(fake_aws_, second.AppendASCII("aws.exe")));
  ASSERT_TRUE(base::CopyFile(fake_aws_, other.AppendASCII("awsx.exe")));
  const std::wstring missing =
      dir.GetPath().AppendASCII("missing").value();

  EXPECT_EQ(AwsCliRunner::FindAwsInPathList(L""), std::nullopt);
  EXPECT_EQ(AwsCliRunner::FindAwsInPathList(missing + L";" + other.value()),
            std::nullopt);
  EXPECT_EQ(AwsCliRunner::FindAwsInPathList(
                missing + L";;" + other.value() + L"; \"" + first.value() +
                L"\\\";" + second.value()),
            first.AppendASCII("aws.exe"));
  EXPECT_EQ(AwsCliRunner::FindAwsInPathList(second.value() + L";" +
                                            first.value()),
            second.AppendASCII("aws.exe"));
}

}  // namespace
}  // namespace bhahma::aws
