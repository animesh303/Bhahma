// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/arn_console_url.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace bhahma::aws {

namespace {

bool IsDigits(std::string_view s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
    return c >= '0' && c <= '9';
  });
}

bool IsAlnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9');
}

// Returns the part after the last '/', or `s` if there is none.
std::string_view LastSegment(std::string_view s) {
  const size_t slash = s.rfind('/');
  return slash == std::string_view::npos ? s : s.substr(slash + 1);
}

// Returns the part before the first '/', or `s` if there is none.
std::string_view FirstSegment(std::string_view s) {
  return s.substr(0, s.find('/'));
}

// Builds console URLs for one ARN's partition and region. Holds a copy of the
// Arn (a few short strings): Chromium style forbids reference members, and this
// component deliberately does not depend on //base for raw_ref.
class UrlBuilder {
 public:
  explicit UrlBuilder(const Arn& arn) : arn_(arn) {}

  // Origin for console pages. Commercial-partition pages use the regional
  // subdomain when the ARN has a region; GovCloud and China use one host and
  // select the region with the ?region= query.
  std::string Origin() const {
    if (arn_.partition == "aws-us-gov") {
      return "https://console.amazonaws-us-gov.com";
    }
    if (arn_.partition == "aws-cn") {
      return "https://console.amazonaws.cn";
    }
    if (!arn_.region.empty()) {
      return "https://" + arn_.region + ".console.aws.amazon.com";
    }
    return "https://console.aws.amazon.com";
  }

  // "?region=R" or "" for global resources.
  std::string RegionQuery() const {
    return arn_.region.empty() ? std::string() : "?region=" + arn_.region;
  }

  // <origin>/<slug>/home?region=R#<fragment>
  std::string Home(std::string_view slug, std::string_view fragment = {}) const {
    std::string url = Origin() + "/" + std::string(slug) + "/home" +
                      RegionQuery();
    if (!fragment.empty()) {
      url += "#" + std::string(fragment);
    }
    return url;
  }

  // <origin>/<path>?region=R
  std::string Path(std::string_view path) const {
    return Origin() + "/" + std::string(path) + RegionQuery();
  }

  std::string S3Origin() const {
    return arn_.partition == "aws" ? "https://s3.console.aws.amazon.com"
                                   : Origin();
  }

  // SQS queue URL, as the SQS console expects it in its fragment.
  std::string SqsQueueUrl() const {
    const std::string suffix =
        arn_.partition == "aws-cn" ? ".amazonaws.com.cn" : ".amazonaws.com";
    return "https://sqs." + arn_.region + suffix + "/" + arn_.account_id +
           "/" + arn_.resource_id;
  }

 private:
  const Arn arn_;
};

using DeepLink = std::optional<std::string>;

DeepLink Ec2Link(const Arn& arn, const UrlBuilder& b) {
  const std::string& t = arn.resource_type;
  const std::string& id = arn.resource_id;
  if (t == "instance") {
    return b.Home("ec2", "InstanceDetails:instanceId=" + id);
  }
  if (t == "volume") {
    return b.Home("ec2", "VolumeDetails:volumeId=" + id);
  }
  if (t == "security-group") {
    return b.Home("ec2", "SecurityGroup:groupId=" + id);
  }
  if (t == "vpc") {
    return b.Home("vpcconsole", "VpcDetails:VpcId=" + id);
  }
  if (t == "subnet") {
    return b.Home("vpcconsole", "SubnetDetails:subnetId=" + id);
  }
  return std::nullopt;
}

DeepLink S3Link(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type == "bucket") {
    return b.S3Origin() + "/s3/buckets/" + arn.resource_id;
  }
  if (arn.resource_type == "object") {
    const std::string_view full = arn.resource_id;
    const size_t slash = full.find('/');
    return b.S3Origin() + "/s3/object/" + std::string(full.substr(0, slash)) +
           "?prefix=" + PercentEncode(full.substr(slash + 1));
  }
  return std::nullopt;
}

DeepLink LambdaLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "function") {
    return std::nullopt;
  }
  // "name" or "name:qualifier" (a version number, an alias, or $LATEST).
  const std::string_view id = arn.resource_id;
  const size_t colon = id.find(':');
  std::string fragment = "/functions/" + std::string(id.substr(0, colon));
  if (colon != std::string_view::npos) {
    const std::string_view qualifier = id.substr(colon + 1);
    if (IsDigits(qualifier)) {
      fragment += "/versions/" + std::string(qualifier);
    } else if (qualifier != "$LATEST") {
      fragment += "/aliases/" + std::string(qualifier);
    }
  }
  return b.Home("lambda", fragment);
}

DeepLink IamLink(const Arn& arn, const UrlBuilder& b) {
  // Names drop any IAM path ("role/service-role/Name" -> "Name").
  const std::string name(LastSegment(arn.resource_id));
  if (arn.resource_type == "role") {
    return b.Home("iam", "/roles/details/" + PercentEncode(name));
  }
  if (arn.resource_type == "user") {
    return b.Home("iam", "/users/details/" + PercentEncode(name));
  }
  if (arn.resource_type == "policy") {
    // Policies are addressed by full ARN (AWS-managed and customer-managed
    // policies can share a name).
    std::string full = "arn:" + arn.partition + ":iam::" + arn.account_id +
                       ":" + arn.resource;
    return b.Home("iam", "/policies/details/" + PercentEncode(full));
  }
  return std::nullopt;
}

DeepLink RdsLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type == "db") {
    return b.Home("rds", "database:id=" + arn.resource_id + ";is-cluster=false");
  }
  if (arn.resource_type == "cluster") {
    return b.Home("rds", "database:id=" + arn.resource_id + ";is-cluster=true");
  }
  return std::nullopt;
}

DeepLink DynamoDbLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "table") {
    return std::nullopt;
  }
  // "Orders", "Orders/stream/<label>" or "Orders/index/<name>": open the table.
  return b.Home("dynamodbv2",
                "table?name=" + std::string(FirstSegment(arn.resource_id)));
}

// The CloudWatch console double-encodes log group and stream names in its
// fragment: '/' -> "%2F" -> "$252F".
std::string CloudWatchEncode(std::string_view name) {
  std::string encoded;
  for (char c : PercentEncode(name)) {
    if (c == '%') {
      encoded += "$25";
    } else {
      encoded += c;
    }
  }
  return encoded;
}

DeepLink LogsLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "log-group") {
    return std::nullopt;
  }
  // "<group>", "<group>:*" or "<group>:log-stream:<stream>".
  std::string_view id = arn.resource_id;
  constexpr std::string_view kStreamMarker = ":log-stream:";
  std::string_view stream;
  if (const size_t pos = id.find(kStreamMarker); pos != std::string_view::npos) {
    stream = id.substr(pos + kStreamMarker.size());
    id = id.substr(0, pos);
  }
  if (id.size() >= 2 && id.substr(id.size() - 2) == ":*") {
    id.remove_suffix(2);
  }
  std::string fragment = "logsV2:log-groups/log-group/" + CloudWatchEncode(id);
  if (!stream.empty() && stream != "*") {
    fragment += "/log-events/" + CloudWatchEncode(stream);
  }
  return b.Home("cloudwatch", fragment);
}

DeepLink EcsLink(const Arn& arn, const UrlBuilder& b) {
  const std::string_view id = arn.resource_id;
  const size_t slash = id.find('/');
  if (arn.resource_type == "cluster") {
    return b.Path("ecs/v2/clusters/" + std::string(id) + "/services");
  }
  // Long ARN format: service/<cluster>/<service>, task/<cluster>/<task-id>.
  // Old short formats carry no cluster name, so they cannot be deep-linked.
  if (slash == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string cluster(id.substr(0, slash));
  const std::string rest(id.substr(slash + 1));
  if (arn.resource_type == "service") {
    return b.Path("ecs/v2/clusters/" + cluster + "/services/" + rest +
                  "/health");
  }
  if (arn.resource_type == "task") {
    return b.Path("ecs/v2/clusters/" + cluster + "/tasks/" + rest +
                  "/configuration");
  }
  return std::nullopt;
}

DeepLink EksLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "cluster") {
    return std::nullopt;
  }
  return b.Home("eks", "/clusters/" + arn.resource_id);
}

DeepLink SqsLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.region.empty() || arn.account_id.empty()) {
    return std::nullopt;
  }
  return b.Home("sqs/v3", "/queues/" + PercentEncode(b.SqsQueueUrl()));
}

std::string FullArn(const Arn& arn) {
  return "arn:" + arn.partition + ":" + arn.service + ":" + arn.region + ":" +
         arn.account_id + ":" + arn.resource;
}

DeepLink SnsLink(const Arn& arn, const UrlBuilder& b) {
  // Topic: "name". Subscription: "name:<uuid>".
  const bool is_subscription =
      arn.resource_id.find(':') != std::string::npos;
  return b.Home("sns/v3", std::string(is_subscription ? "/subscription/"
                                                      : "/topic/") +
                              FullArn(arn));
}

DeepLink CloudFormationLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "stack") {
    return std::nullopt;
  }
  return b.Home("cloudformation",
                "/stacks/stackinfo?stackId=" + PercentEncode(FullArn(arn)));
}

DeepLink KmsLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "key") {
    return std::nullopt;
  }
  return b.Home("kms", "/kms/keys/" + arn.resource_id);
}

DeepLink SecretsManagerLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type != "secret") {
    return std::nullopt;
  }
  // Secret ARNs end in "-" plus 6 random characters that are not part of the
  // name the console expects.
  std::string_view name = arn.resource_id;
  if (name.size() > 7 && name[name.size() - 7] == '-' &&
      std::all_of(name.end() - 6, name.end(), IsAlnum)) {
    name.remove_suffix(7);
  }
  return b.Origin() + "/secretsmanager/secret?name=" + PercentEncode(name) +
         (arn.region.empty() ? "" : "&region=" + arn.region);
}

DeepLink StepFunctionsLink(const Arn& arn, const UrlBuilder& b) {
  if (arn.resource_type == "stateMachine") {
    return b.Home("states",
                  "/statemachines/view/" + PercentEncode(FullArn(arn)));
  }
  if (arn.resource_type == "execution") {
    return b.Home("states",
                  "/v2/executions/details/" + PercentEncode(FullArn(arn)));
  }
  return std::nullopt;
}

using LinkFn = DeepLink (*)(const Arn&, const UrlBuilder&);

constexpr std::array<std::pair<std::string_view, LinkFn>, 16> kDeepLinks = {{
    {"cloudformation", CloudFormationLink},
    {"dynamodb", DynamoDbLink},
    {"ec2", Ec2Link},
    {"ecs", EcsLink},
    {"eks", EksLink},
    {"iam", IamLink},
    {"kms", KmsLink},
    {"lambda", LambdaLink},
    {"logs", LogsLink},
    {"rds", RdsLink},
    {"s3", S3Link},
    {"secretsmanager", SecretsManagerLink},
    {"sns", SnsLink},
    {"sqs", SqsLink},
    {"states", StepFunctionsLink},
    {"", nullptr},  // Sentinel keeps the array size explicit.
}};

// ARN service names whose console lives under a different path.
constexpr std::array<std::pair<std::string_view, std::string_view>, 5>
    kConsoleSlugs = {{
        {"logs", "cloudwatch"},
        {"dynamodb", "dynamodbv2"},
        {"elasticloadbalancing", "ec2"},
        {"execute-api", "apigateway"},
        {"ssm", "systems-manager"},
    }};

std::string_view ConsoleSlug(std::string_view service) {
  for (const auto& [arn_service, slug] : kConsoleSlugs) {
    if (arn_service == service) {
      return slug;
    }
  }
  return service;
}

}  // namespace

std::string PercentEncode(std::string_view text) {
  static constexpr std::array<char, 16> kHex = {'0', '1', '2', '3', '4', '5',
                                                '6', '7', '8', '9', 'A', 'B',
                                                'C', 'D', 'E', 'F'};
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (IsAlnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else {
      const auto byte = static_cast<unsigned char>(c);
      out += '%';
      out += kHex[byte >> 4];
      out += kHex[byte & 0x0F];
    }
  }
  return out;
}

ConsoleLink ConsoleLinkForArn(const Arn& arn) {
  const UrlBuilder builder(arn);
  for (const auto& [service, fn] : kDeepLinks) {
    if (fn && service == arn.service) {
      if (DeepLink url = fn(arn, builder)) {
        return ConsoleLink{std::move(*url), true};
      }
      break;
    }
  }
  return ConsoleLink{builder.Home(ConsoleSlug(arn.service)), false};
}

}  // namespace bhahma::aws
