// Copyright 2026 The Bhahma Authors.
//
// Offline catalog of AWS console services (PAL-R3). Pure C++20, no //base.
// The data is resources/services.json, embedded at build time by
// embed_json.py and parsed on first use.

#ifndef BHAHMA_COMPONENTS_AWS_SERVICE_CATALOG_H_
#define BHAHMA_COMPONENTS_AWS_SERVICE_CATALOG_H_

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bhahma::aws {

struct AwsService {
  std::string id;                    // Lower case, e.g. "lambda".
  std::string name;                  // Display name, e.g. "Lambda".
  std::vector<std::string> aliases;  // Lower case, e.g. "fn", "functions".
  // Console path with an optional "{region}" placeholder, starting with '/'.
  std::string path;
  // Global services (IAM, Route 53...) live on console.aws.amazon.com; the
  // others on <region>.console.aws.amazon.com.
  bool global = false;
};

class ServiceCatalog {
 public:
  // Region used when a regional service is opened without one.
  static constexpr std::string_view kDefaultRegion = "us-east-1";

  // The bundled catalog, parsed on the first call. Thread-safe.
  static const ServiceCatalog& Get();

  // Parses a catalog: a JSON array of objects with string "id", "name" and
  // "path", an optional string array "aliases" and an optional boolean
  // "global". Returns nullopt on malformed JSON, a missing field, a path not
  // starting with '/', or an id or alias used twice.
  static std::optional<ServiceCatalog> Parse(std::string_view json);

  ServiceCatalog(ServiceCatalog&&);
  ServiceCatalog& operator=(ServiceCatalog&&);
  ~ServiceCatalog();

  const std::vector<AwsService>& services() const { return services_; }

  // Finds a service by id, alias or display name, ignoring ASCII case and
  // surrounding spaces. Returns nullptr if there is none.
  const AwsService* Find(std::string_view id_alias_or_name) const;

  // The console URL of `service` in `region`. An empty region, or one that is
  // not lower-case letters, digits and '-', is replaced by kDefaultRegion.
  static std::string ConsoleUrl(const AwsService& service,
                                std::string_view region);

 private:
  ServiceCatalog();

  std::vector<AwsService> services_;
  // Lower-case id, alias or name -> index into services_.
  std::unordered_map<std::string, size_t> index_;
};

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_SERVICE_CATALOG_H_
