// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/console_signin.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_service.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/simple_message_box.h"
#include "ui/base/base_window.h"
#include "ui/gfx/native_ui_types.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "components/sessions/core/session_id.h"
#include "content/public/browser/storage_partition.h"
#include "net/base/net_errors.h"
#include "net/cookies/site_for_cookies.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

namespace bhahma::containers {
namespace {

constexpr size_t kMaxResponseBytes = 64 * 1024;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("bhahma_console_signin", R"(
        semantics {
          sender: "Bhahma AWS console sign-in"
          description:
            "Exchanges temporary AWS credentials from the AWS CLI for a "
            "console sign-in token at the AWS federation endpoint, then "
            "signs the profile's container in to the AWS console."
          trigger: "The user picks Open console for an AWS profile."
          data: "Temporary AWS credentials and the sign-in token."
          destination: OTHER
          destination_other: "The AWS federation endpoint (AWS sign-in)."
        }
        policy {
          cookies_allowed: YES
          cookies_store: "The AWS profile's container storage partition."
          setting: "AWS mode on bhahma://performance (off by default)."
          policy_exception_justification: "Bhahma feature, user-initiated."
        })");

GURL& FederationOverride() {
  static base::NoDestructor<GURL> url;
  return *url;
}

void Wipe(std::string& secret) {
  std::fill(secret.begin(), secret.end(), '\0');
  secret.clear();
  secret.shrink_to_fit();
}

enum class Partition { kAws, kGov, kCn };
Partition PartitionOf(const std::string& region) {
  if (region.starts_with("us-gov-")) {
    return Partition::kGov;
  }
  if (region.starts_with("cn-")) {
    return Partition::kCn;
  }
  return Partition::kAws;
}

std::string RegionOrDefault(const std::string& region) {
  if (region.empty()) {
    return "us-east-1";
  }
  for (char c : region) {
    if (!base::IsAsciiLower(c) && !base::IsAsciiDigit(c) && c != '-') {
      return "us-east-1";
    }
  }
  return region;
}

bool LooksLikeExpiredSso(const std::string& stderr_text) {
  const std::string lower = base::ToLowerASCII(stderr_text);
  return lower.find("sso") != std::string::npos &&
         (lower.find("expired") != std::string::npos ||
          lower.find("refresh failed") != std::string::npos ||
          lower.find("sso login") != std::string::npos);
}

// The first non-empty line, shortened: CLI errors never contain the
// credentials we are asking for, but keep messages short anyway.
std::string FirstLine(const std::string& text) {
  const std::vector<std::string_view> lines = base::SplitStringPiece(
      text, "\r\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  return lines.empty() ? std::string()
                       : std::string(lines.front().substr(0, 300));
}

BrowserWindowInterface* FindWindow(SessionID id, Profile* profile) {
  BrowserWindowInterface* match = nullptr;
  BrowserWindowInterface* fallback = nullptr;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() != profile ||
            window->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
          return true;
        }
        if (window->GetSessionID() == id) {
          match = window;
          return false;
        }
        if (!fallback) {
          fallback = window;
        }
        return true;
      });
  return match ? match : fallback;
}

class SignInFlow : public aws::AwsProfileService::Observer {
 public:
  SignInFlow(BrowserWindowInterface* window,
             std::string aws_profile,
             ConfirmSsoLoginCallback confirm,
             SignInDoneCallback done,
             GURL destination)
      : profile_(window->GetProfile()),
        window_id_(window->GetSessionID()),
        aws_profile_(std::move(aws_profile)),
        confirm_(std::move(confirm)),
        done_(std::move(done)),
        destination_(std::move(destination)) {}

  ~SignInFlow() override { WipeAll(); }

  void Start() {
    aws::AwsProfileService* profiles =
        aws::AwsProfileServiceFactory::GetForProfile(profile_);
    if (!profiles || !ContainerServiceFactory::GetForProfile(profile_)) {
      return Finish(SignInError::kAwsModeOff, "Turn on AWS mode first.");
    }
    if (!profiles->loaded()) {
      observation_.Observe(profiles);  // Loads the config.
      return;
    }
    WithProfiles(profiles);
  }

 private:
  // aws::AwsProfileService::Observer:
  void OnAwsProfilesChanged() override {
    aws::AwsProfileService* profiles = observation_.GetSource();
    observation_.Reset();
    WithProfiles(profiles);
  }

  void WithProfiles(aws::AwsProfileService* profiles) {
    const aws::AwsProfile* found = profiles->FindProfile(aws_profile_);
    if (!found) {
      return Finish(SignInError::kUnknownProfile,
                    "There is no AWS profile named " + aws_profile_ + ".");
    }
    if (found->type == aws::AwsProfileType::kStaticKeys) {
      return Finish(SignInError::kStaticKeys, StaticKeysMessage());
    }
    region_ = RegionOrDefault(found->region);
    if (!destination_.is_valid()) {
      destination_ = ConsoleHomeUrl(region_);
    }
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&aws::AwsCliRunner::FindAwsExecutable),
        base::BindOnce(&SignInFlow::OnFoundCli, weak_factory_.GetWeakPtr()));
  }

  std::string StaticKeysMessage() const {
    return "The AWS profile " + aws_profile_ +
           " uses long-term access keys. Console sign-in needs temporary "
           "credentials (SSO, an assumed role or credential_process).";
  }

  void OnFoundCli(std::optional<base::FilePath> aws_exe) {
    if (!aws_exe) {
      return Finish(SignInError::kCliMissing,
                    "Console sign-in needs AWS CLI v2. Install it from "
                    "https://aws.amazon.com/cli/ and try again.");
    }
    runner_ = std::make_unique<aws::AwsCliRunner>(*aws_exe);
    ExportCredentials();
  }

  void ExportCredentials() {
    WipeAll();
    job_ = runner_->Run(
        {"configure", "export-credentials", "--profile", aws_profile_,
         "--format", "process"},
        aws::AwsCliRunner::Options(),
        base::BindRepeating(&SignInFlow::OnOutput, weak_factory_.GetWeakPtr()),
        base::BindOnce(&SignInFlow::OnExported, weak_factory_.GetWeakPtr()));
  }

  void OnOutput(aws::AwsCliRunner::Stream stream, std::string chunk) {
    std::string& target =
        stream == aws::AwsCliRunner::Stream::kStdout ? stdout_ : stderr_;
    target.append(chunk);
    Wipe(chunk);
  }

  void OnExported(aws::AwsCliRunner::Result result) {
    job_.reset();
    if (!result.launched || result.timed_out || result.exit_code != 0) {
      if (LooksLikeExpiredSso(stderr_) && !retried_ && confirm_) {
        retried_ = true;
        std::move(confirm_).Run(
            aws_profile_, base::BindOnce(&SignInFlow::OnSsoAnswer,
                                         weak_factory_.GetWeakPtr()));
        return;
      }
      if (LooksLikeExpiredSso(stderr_)) {
        return Finish(SignInError::kSsoExpired,
                      "The AWS SSO session for " + aws_profile_ +
                          " has expired. Run aws sso login --profile " +
                          aws_profile_ + ".");
      }
      return Finish(SignInError::kCliFailed,
                    result.timed_out ? std::string("The AWS CLI timed out.")
                                     : "The AWS CLI failed: " +
                                           FirstLine(stderr_));
    }

    std::optional<base::DictValue> creds = base::JSONReader::ReadDict(
        stdout_, base::JSON_PARSE_RFC);
    Wipe(stdout_);
    const std::string* key = creds ? creds->FindString("AccessKeyId") : nullptr;
    const std::string* secret =
        creds ? creds->FindString("SecretAccessKey") : nullptr;
    const std::string* token =
        creds ? creds->FindString("SessionToken") : nullptr;
    if (!key || !secret) {
      return Finish(SignInError::kCliFailed,
                    "The AWS CLI returned no credentials.");
    }
    if (!token || token->empty()) {
      return Finish(SignInError::kStaticKeys, StaticKeysMessage());
    }
    std::string session;
    base::JSONWriter::Write(base::DictValue()
                                .Set("sessionId", *key)
                                .Set("sessionKey", *secret)
                                .Set("sessionToken", *token),
                            &session);
    std::string body = "Action=getSigninToken&Session=" +
                       base::EscapeQueryParamValue(session, /*use_plus=*/true);
    Wipe(session);
    // The parsed dictionary holds the secrets too.
    if (std::string* s = creds->FindString("SecretAccessKey")) {
      Wipe(*s);
    }
    if (std::string* s = creds->FindString("SessionToken")) {
      Wipe(*s);
    }
    RequestSigninToken(std::move(body));
  }

  void OnSsoAnswer(bool run_login) {
    if (!run_login) {
      return Finish(SignInError::kSsoExpired,
                    "The AWS SSO session for " + aws_profile_ +
                        " has expired.");
    }
    WipeAll();
    aws::AwsCliRunner::Options options;
    options.timeout = base::Minutes(5);  // The user signs in in a browser.
    job_ = runner_->Run(
        {"sso", "login", "--profile", aws_profile_}, std::move(options),
        base::DoNothing(),
        base::BindOnce(&SignInFlow::OnSsoLogin, weak_factory_.GetWeakPtr()));
  }

  void OnSsoLogin(aws::AwsCliRunner::Result result) {
    job_.reset();
    if (!result.launched || result.exit_code != 0) {
      return Finish(SignInError::kSsoExpired,
                    "aws sso login --profile " + aws_profile_ +
                        " did not finish.");
    }
    ExportCredentials();  // The one retry.
  }

  void RequestSigninToken(std::string body) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = Endpoint();
    request->method = "POST";
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    loader_ = network::SimpleURLLoader::Create(std::move(request),
                                               kTrafficAnnotation);
    loader_->AttachStringForUpload(body, "application/x-www-form-urlencoded");
    Wipe(body);
    loader_->DownloadToString(
        profile_->GetDefaultStoragePartition()
            ->GetURLLoaderFactoryForBrowserProcess()
            .get(),
        base::BindOnce(&SignInFlow::OnSigninToken, weak_factory_.GetWeakPtr()),
        kMaxResponseBytes);
  }

  void OnSigninToken(std::optional<std::string> response) {
    const int code = loader_->ResponseInfo() && loader_->ResponseInfo()->headers
                         ? loader_->ResponseInfo()->headers->response_code()
                         : 0;
    loader_.reset();
    std::optional<base::DictValue> json =
        response && code == 200 ? base::JSONReader::ReadDict(*response, base::JSON_PARSE_RFC)
                                : std::nullopt;
    if (response) {
      Wipe(*response);
    }
    std::string* token = json ? json->FindString("SigninToken") : nullptr;
    if (!token || token->empty()) {
      return Finish(SignInError::kFederationFailed,
                    "AWS sign-in did not accept the credentials for " +
                        aws_profile_ + ".");
    }
    GURL login(base::StrCat(
        {Endpoint().spec(), "?Action=login&Issuer=Bhahma&Destination=",
         base::EscapeQueryParamValue(destination_.spec(), true),
         "&SigninToken=", base::EscapeQueryParamValue(*token, true)}));
    Wipe(*token);
    SignInContainer(std::move(login));
  }

  void SignInContainer(GURL login) {
    ContainerService* service = ContainerServiceFactory::GetForProfile(profile_);
    if (!service) {
      return Finish(SignInError::kAwsModeOff, "Turn on AWS mode first.");
    }
    container_id_ = service->EnsureForProfile(aws_profile_).id;
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = login;
    request->method = "GET";
    request->credentials_mode = network::mojom::CredentialsMode::kInclude;
    request->site_for_cookies = net::SiteForCookies::FromUrl(login);
    loader_ = network::SimpleURLLoader::Create(std::move(request),
                                               kTrafficAnnotation);
    // The response's cookies are stored before the redirect, which leads to
    // the console: stop there and open the console in a tab instead.
    loader_->SetOnRedirectCallback(base::BindRepeating(
        &SignInFlow::OnLoginRedirect, weak_factory_.GetWeakPtr()));
    loader_->DownloadHeadersOnly(
        profile_->GetStoragePartition(service->PartitionConfig(container_id_))
            ->GetURLLoaderFactoryForBrowserProcess()
            .get(),
        base::BindOnce(&SignInFlow::OnLoginHeaders,
                       weak_factory_.GetWeakPtr()));
  }

  void OnLoginRedirect(const GURL& url_before_redirect,
                       const net::RedirectInfo& redirect_info,
                       const network::mojom::URLResponseHead& head,
                       std::vector<std::string>* removed_headers) {
    loader_.reset();  // Allowed inside the callback.
    OpenConsoleTab();
  }

  void OnLoginHeaders(scoped_refptr<net::HttpResponseHeaders> headers) {
    loader_.reset();
    if (!headers || headers->response_code() >= 400) {
      return Finish(SignInError::kFederationFailed,
                    "AWS sign-in failed for " + aws_profile_ + ".");
    }
    OpenConsoleTab();
  }

  void OpenConsoleTab() {
    ContainerService* service = ContainerServiceFactory::GetForProfile(profile_);
    BrowserWindowInterface* window = FindWindow(window_id_, profile_);
    content::WebContents* tab =
        service && window ? service->OpenTab(window, container_id_,
                                             destination_)
                          : nullptr;
    if (!tab) {
      return Finish(SignInError::kAwsModeOff, "No browser window is open.");
    }
    SignInResult result;
    result.tab = tab;
    Finish(std::move(result));
  }

  GURL Endpoint() const {
    return FederationOverride().is_valid() ? FederationOverride()
                                           : FederationEndpoint(region_);
  }

  void WipeAll() {
    Wipe(stdout_);
    Wipe(stderr_);
  }

  void Finish(SignInError error, std::string message) {
    SignInResult result;
    result.error = error;
    result.message = std::move(message);
    Finish(std::move(result));
  }

  void Finish(SignInResult result) {
    WipeAll();
    SignInDoneCallback done = std::move(done_);
    delete this;  // Self-owned.
    if (done) {
      std::move(done).Run(std::move(result));
    }
  }

  const raw_ptr<Profile> profile_;
  const SessionID window_id_;
  const std::string aws_profile_;
  ConfirmSsoLoginCallback confirm_;
  SignInDoneCallback done_;
  GURL destination_;
  std::string region_;
  std::string container_id_;
  bool retried_ = false;
  std::unique_ptr<aws::AwsCliRunner> runner_;
  std::unique_ptr<aws::AwsCliRunner::Job> job_;
  std::string stdout_;
  std::string stderr_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::ScopedObservation<aws::AwsProfileService,
                          aws::AwsProfileService::Observer>
      observation_{this};
  base::WeakPtrFactory<SignInFlow> weak_factory_{this};
};

}  // namespace

void OpenConsole(BrowserWindowInterface* window,
                 const std::string& aws_profile,
                 ConfirmSsoLoginCallback confirm_sso_login,
                 SignInDoneCallback done,
                 const GURL& destination) {
  if (!window) {
    std::move(done).Run({SignInError::kAwsModeOff, "No browser window."});
    return;
  }
  (new SignInFlow(window, aws_profile, std::move(confirm_sso_login),
                  std::move(done), destination))
      ->Start();
}

void OpenConsoleFromUi(BrowserWindowInterface* window,
                       const std::string& aws_profile) {
  if (!window) {
    return;
  }
  Profile* profile = window->GetProfile();
  const SessionID id = window->GetSessionID();
  // The window the prompt belongs to, if it is still open.
  auto parent = [profile, id]() -> gfx::NativeWindow {
    BrowserWindowInterface* w = FindWindow(id, profile);
    return w && w->GetWindow() ? w->GetWindow()->GetNativeWindow()
                               : gfx::NativeWindow();
  };
  OpenConsole(
      window, aws_profile,
      base::BindOnce(
          [](decltype(parent) parent, const std::string& name,
             base::OnceCallback<void(bool)> answer) {
            chrome::ShowQuestionMessageBoxAsync(
                parent(), u"AWS SSO session expired",
                base::UTF8ToUTF16("The AWS SSO session for " + name +
                                  " has expired. Run aws sso login --profile " +
                                  name + " now? It opens a browser page to "
                                         "sign in."),
                base::BindOnce(
                    [](base::OnceCallback<void(bool)> answer,
                       chrome::MessageBoxResult result) {
                      std::move(answer).Run(result ==
                                            chrome::MESSAGE_BOX_RESULT_YES);
                    },
                    std::move(answer)));
          },
          parent),
      base::BindOnce(
          [](decltype(parent) parent, SignInResult result) {
            if (result.error != SignInError::kNone) {
              chrome::ShowWarningMessageBoxAsync(
                  parent(), u"Could not open the AWS console",
                  base::UTF8ToUTF16(result.message));
            }
          },
          parent));
}

GURL ConsoleHomeUrl(const std::string& region) {
  const std::string r = RegionOrDefault(region);
  const char* host = "console.aws.amazon.com";
  switch (PartitionOf(r)) {
    case Partition::kGov:
      host = "console.amazonaws-us-gov.com";
      break;
    case Partition::kCn:
      host = "console.amazonaws.cn";
      break;
    case Partition::kAws:
      break;
  }
  return GURL(base::StrCat(
      {"https://", r, ".", host, "/console/home?region=", r}));
}

GURL FederationEndpoint(const std::string& region) {
  switch (PartitionOf(RegionOrDefault(region))) {
    case Partition::kGov:
      return GURL("https://signin.amazonaws-us-gov.com/federation");
    case Partition::kCn:
      return GURL("https://signin.amazonaws.cn/federation");
    case Partition::kAws:
      return GURL("https://signin.aws.amazon.com/federation");
  }
}

void SetFederationEndpointForTesting(const GURL& endpoint) {
  FederationOverride() = endpoint;
}

}  // namespace bhahma::containers
