// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/service_catalog.h"

#include <utility>

#include "bhahma/components/aws/services_json.h"  // Generated: kServicesJson.

namespace bhahma::aws {
namespace {

std::string ToLowerAscii(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return out;
}

std::string_view TrimSpaces(std::string_view text) {
  while (!text.empty() && text.front() == ' ') {
    text.remove_prefix(1);
  }
  while (!text.empty() && text.back() == ' ') {
    text.remove_suffix(1);
  }
  return text;
}

// A minimal JSON reader for the catalog's shape: an array of flat objects
// whose values are strings, arrays of strings or booleans. Escapes other than
// \" \\ \/ \n \t are rejected; the catalog is plain ASCII.
class Reader {
 public:
  explicit Reader(std::string_view text) : text_(text) {}

  bool AtEnd() {
    SkipSpace();
    return pos_ == text_.size();
  }

  bool Consume(char c) {
    SkipSpace();
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }

  bool Peek(char c) {
    SkipSpace();
    return pos_ < text_.size() && text_[pos_] == c;
  }

  std::optional<std::string> String() {
    if (!Consume('"')) {
      return std::nullopt;
    }
    std::string out;
    while (pos_ < text_.size()) {
      char c = text_[pos_++];
      if (c == '"') {
        return out;
      }
      if (c == '\\') {
        if (pos_ == text_.size()) {
          return std::nullopt;
        }
        switch (text_[pos_++]) {
          case '"':
            c = '"';
            break;
          case '\\':
            c = '\\';
            break;
          case '/':
            c = '/';
            break;
          case 'n':
            c = '\n';
            break;
          case 't':
            c = '\t';
            break;
          default:
            return std::nullopt;
        }
      } else if (static_cast<unsigned char>(c) < 0x20) {
        return std::nullopt;
      }
      out.push_back(c);
    }
    return std::nullopt;
  }

  std::optional<bool> Bool() {
    SkipSpace();
    if (text_.substr(pos_).starts_with("true")) {
      pos_ += 4;
      return true;
    }
    if (text_.substr(pos_).starts_with("false")) {
      pos_ += 5;
      return false;
    }
    return std::nullopt;
  }

  std::optional<std::vector<std::string>> StringArray() {
    if (!Consume('[')) {
      return std::nullopt;
    }
    std::vector<std::string> out;
    if (Consume(']')) {
      return out;
    }
    do {
      std::optional<std::string> item = String();
      if (!item) {
        return std::nullopt;
      }
      out.push_back(std::move(*item));
    } while (Consume(','));
    if (!Consume(']')) {
      return std::nullopt;
    }
    return out;
  }

 private:
  void SkipSpace() {
    while (pos_ < text_.size() &&
           (text_[pos_] == ' ' || text_[pos_] == '\n' || text_[pos_] == '\r' ||
            text_[pos_] == '\t')) {
      ++pos_;
    }
  }

  std::string_view text_;
  size_t pos_ = 0;
};

std::optional<AwsService> ReadService(Reader& reader) {
  if (!reader.Consume('{')) {
    return std::nullopt;
  }
  AwsService service;
  bool has_id = false;
  bool has_name = false;
  bool has_path = false;
  if (!reader.Consume('}')) {
    do {
      std::optional<std::string> key = reader.String();
      if (!key || !reader.Consume(':')) {
        return std::nullopt;
      }
      if (*key == "aliases") {
        std::optional<std::vector<std::string>> aliases = reader.StringArray();
        if (!aliases) {
          return std::nullopt;
        }
        for (const std::string& alias : *aliases) {
          service.aliases.push_back(ToLowerAscii(TrimSpaces(alias)));
        }
      } else if (*key == "global") {
        std::optional<bool> global = reader.Bool();
        if (!global) {
          return std::nullopt;
        }
        service.global = *global;
      } else {
        std::optional<std::string> value = reader.String();
        if (!value) {
          return std::nullopt;
        }
        if (*key == "id") {
          service.id = ToLowerAscii(TrimSpaces(*value));
          has_id = !service.id.empty();
        } else if (*key == "name") {
          service.name = std::move(*value);
          has_name = !service.name.empty();
        } else if (*key == "path") {
          service.path = std::move(*value);
          has_path = service.path.starts_with('/');
        } else {
          return std::nullopt;  // Unknown key: likely a typo in the data.
        }
      }
    } while (reader.Consume(','));
    if (!reader.Consume('}')) {
      return std::nullopt;
    }
  }
  if (!has_id || !has_name || !has_path) {
    return std::nullopt;
  }
  return service;
}

}  // namespace

ServiceCatalog::ServiceCatalog() = default;
ServiceCatalog::ServiceCatalog(ServiceCatalog&&) = default;
ServiceCatalog& ServiceCatalog::operator=(ServiceCatalog&&) = default;
ServiceCatalog::~ServiceCatalog() = default;

// static
const ServiceCatalog& ServiceCatalog::Get() {
  // Parsed once, on the first AWS query (PAL-R3 AC2). The bundled data is
  // checked by unit tests, so a parse failure only leaves the catalog empty.
  static const ServiceCatalog* const catalog = [] {
    std::optional<ServiceCatalog> parsed = Parse(kServicesJson);
    return parsed ? new ServiceCatalog(std::move(*parsed))
                  : new ServiceCatalog();
  }();
  return *catalog;
}

// static
std::optional<ServiceCatalog> ServiceCatalog::Parse(std::string_view json) {
  Reader reader(json);
  ServiceCatalog catalog;
  if (!reader.Consume('[')) {
    return std::nullopt;
  }
  if (!reader.Peek(']')) {
    do {
      std::optional<AwsService> service = ReadService(reader);
      if (!service) {
        return std::nullopt;
      }
      catalog.services_.push_back(std::move(*service));
    } while (reader.Consume(','));
  }
  if (!reader.Consume(']') || !reader.AtEnd()) {
    return std::nullopt;
  }

  // Ids and aliases must be unique; display names are added where they do not
  // clash, so "Lambda" finds the same service as "lambda".
  for (size_t i = 0; i < catalog.services_.size(); ++i) {
    const AwsService& service = catalog.services_[i];
    if (!catalog.index_.emplace(service.id, i).second) {
      return std::nullopt;
    }
    for (const std::string& alias : service.aliases) {
      if (alias.empty() || !catalog.index_.emplace(alias, i).second) {
        return std::nullopt;
      }
    }
  }
  for (size_t i = 0; i < catalog.services_.size(); ++i) {
    catalog.index_.emplace(ToLowerAscii(catalog.services_[i].name), i);
  }
  return catalog;
}

const AwsService* ServiceCatalog::Find(
    std::string_view id_alias_or_name) const {
  auto it = index_.find(ToLowerAscii(TrimSpaces(id_alias_or_name)));
  return it == index_.end() ? nullptr : &services_[it->second];
}

// static
std::string ServiceCatalog::ConsoleUrl(const AwsService& service,
                                       std::string_view region) {
  // The region ends up in the host name, so only accept region-shaped text.
  const bool valid_region =
      !region.empty() && region.size() <= 32 &&
      region.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") ==
          std::string_view::npos;
  if (!valid_region) {
    region = kDefaultRegion;
  }
  std::string url = "https://";
  if (!service.global) {
    url.append(region).append(".");
  }
  url.append("console.aws.amazon.com");
  constexpr std::string_view kPlaceholder = "{region}";
  std::string_view path = service.path;
  for (size_t at; (at = path.find(kPlaceholder)) != std::string_view::npos;) {
    url.append(path.substr(0, at)).append(region);
    path.remove_prefix(at + kPlaceholder.size());
  }
  url.append(path);
  return url;
}

}  // namespace bhahma::aws
