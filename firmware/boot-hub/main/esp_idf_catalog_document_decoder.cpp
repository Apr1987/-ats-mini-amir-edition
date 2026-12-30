#include "esp_idf_catalog_document_decoder.hpp"

#include "cJSON.h"
#include "mbedtls/md.h"
#include "mbedtls/pk.h"

#include <cstring>
#include <limits>
#include <initializer_list>
#include <string>
#include <utility>

namespace amir::boot_hub {
namespace {
constexpr std::size_t kMaximumTextBytes = 512U;

bool safeJsonNesting(const std::uint8_t* data, std::size_t size) {
  std::size_t depth = 0;
  bool in_string = false;
  bool escaped = false;
  for (std::size_t i = 0; i < size; ++i) {
    const char ch = static_cast<char>(data[i]);
    if (in_string) {
      if (escaped) {
        escaped = false;
        // cJSON exposes decoded strings as NUL-terminated C strings. Reject
        // escaped U+0000 before parsing so field validation cannot silently
        // accept a truncated key, project ID, URL, or digest.
        if (ch == 'u' && i + 4U < size &&
            data[i + 1U] == '0' && data[i + 2U] == '0' &&
            data[i + 3U] == '0' && data[i + 4U] == '0') return false;
      } else if (ch == '\\') escaped = true;
      else if (ch == '"') in_string = false;
      else if (static_cast<unsigned char>(ch) < 0x20U) return false;
      continue;
    }
    if (ch == '"') in_string = true;
    else if (ch == '{' || ch == '[') {
      if (++depth > 32U) return false;
    } else if (ch == '}' || ch == ']') {
      if (depth == 0U) return false;
      --depth;
    }
  }
  return !in_string && !escaped && depth == 0U;
}

bool hasOnlyKeys(const cJSON* object,
                 std::initializer_list<const char*> allowed) {
  if (!cJSON_IsObject(object)) return false;
  for (const cJSON* item = object->child; item != nullptr; item = item->next) {
    if (item->string == nullptr) return false;
    bool found = false;
    for (const char* key : allowed) {
      if (std::strcmp(item->string, key) == 0) { found = true; break; }
    }
    if (!found) return false;
    for (const cJSON* prior = object->child; prior != item; prior = prior->next) {
      if (prior->string != nullptr &&
          std::strcmp(prior->string, item->string) == 0) return false;
    }
  }
  return true;
}

const cJSON* member(const cJSON* object, const char* key) {
  return cJSON_GetObjectItemCaseSensitive(object, key);
}

bool requiredString(const cJSON* object, const char* key,
                    std::string& output, std::size_t maximum,
                    bool allow_empty = false) {
  const cJSON* item = member(object, key);
  if (!cJSON_IsString(item) || item->valuestring == nullptr) return false;
  const std::size_t length = std::strlen(item->valuestring);
  if (length > maximum || (!allow_empty && length == 0U)) return false;
  output.assign(item->valuestring, length);
  return true;
}

bool optionalString(const cJSON* object, const char* key,
                    std::string& output, std::size_t maximum,
                    bool allow_empty = true) {
  const cJSON* item = member(object, key);
  if (item == nullptr) { output.clear(); return true; }
  return requiredString(object, key, output, maximum, allow_empty);
}

bool requiredInteger(const cJSON* object, const char* key,
                     std::uint32_t minimum, std::uint32_t maximum,
                     std::uint32_t& output) {
  const cJSON* item = member(object, key);
  if (!cJSON_IsNumber(item) || item->valuedouble < minimum ||
      item->valuedouble > maximum ||
      item->valuedouble != static_cast<double>(item->valueint)) return false;
  output = static_cast<std::uint32_t>(item->valueint);
  return true;
}

bool optionalBoolean(const cJSON* object, const char* key, bool fallback,
                     bool& output) {
  const cJSON* item = member(object, key);
  if (item == nullptr) { output = fallback; return true; }
  if (!cJSON_IsBool(item)) return false;
  output = cJSON_IsTrue(item);
  return true;
}

bool requiredUint64String(const cJSON* object, const char* key, std::uint64_t& output) {
  const cJSON* item=member(object,key);
  if(!cJSON_IsString(item)||item->valuestring==nullptr)return false;
  const char* p=item->valuestring;const std::size_t n=std::strlen(p);
  if(n==0U||n>20U||(n>1U&&p[0]=='0'))return false;
  std::uint64_t value=0;
  for(std::size_t i=0;i<n;++i){
    if(p[i]<'0'||p[i]>'9')return false;
    const auto digit=static_cast<std::uint64_t>(p[i]-'0');
    if(value>(std::numeric_limits<std::uint64_t>::max()-digit)/10U)return false;
    value=value*10U+digit;
  }
  output=value;return true;
}

bool validProjectId(const std::string& value) {
  if (value.size() < 2U || value.size() > 31U) return false;
  const auto valid_first = [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9');
  };
  const auto valid_rest = [&](char ch) {
    return valid_first(ch) || ch == '-';
  };
  if (!valid_first(value.front())) return false;
  for (std::size_t i = 1; i < value.size(); ++i)
    if (!valid_rest(value[i])) return false;
  return true;
}

bool validDateTime(std::string_view value) {
  const auto digit = [&](std::size_t i) {
    return i < value.size() && value[i] >= '0' && value[i] <= '9';
  };
  const auto number = [&](std::size_t pos, std::size_t count) {
    unsigned result = 0;
    for (std::size_t i = 0; i < count; ++i) {
      if (!digit(pos + i)) return 100000U;
      result = result * 10U + static_cast<unsigned>(value[pos + i] - '0');
    }
    return result;
  };
  if (value.size() < 20U || value[4] != '-' || value[7] != '-' ||
      value[10] != 'T' || value[13] != ':' || value[16] != ':')
    return false;
  const unsigned year = number(0, 4);
  const unsigned month = number(5, 2);
  const unsigned day = number(8, 2);
  const unsigned hour = number(11, 2);
  const unsigned minute = number(14, 2);
  const unsigned second = number(17, 2);
  if (year == 100000U || month < 1U || month > 12U ||
      hour > 23U || minute > 59U || second > 59U) return false;
  static constexpr unsigned days[] =
      {31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};
  const bool leap = (year % 4U == 0U && year % 100U != 0U) ||
                    year % 400U == 0U;
  const unsigned max_day = days[month - 1U] + ((month == 2U && leap) ? 1U : 0U);
  if (day < 1U || day > max_day) return false;

  std::size_t pos = 19U;
  if (pos < value.size() && value[pos] == '.') {
    ++pos;
    const std::size_t fraction_start = pos;
    while (digit(pos)) ++pos;
    if (pos == fraction_start) return false;
  }
  if (pos < value.size() && value[pos] == 'Z')
    return pos + 1U == value.size();
  if (pos + 6U != value.size() ||
      (value[pos] != '+' && value[pos] != '-') ||
      value[pos + 3U] != ':') return false;
  const unsigned offset_hour = number(pos + 1U, 2U);
  const unsigned offset_minute = number(pos + 4U, 2U);
  return offset_hour <= 23U && offset_minute <= 59U;
}

std::uint8_t boardBit(const char* variant) {
  if (std::strcmp(variant, "ospi") == 0) return CatalogBoardOspi;
  if (std::strcmp(variant, "qspi") == 0) return CatalogBoardQspi;
  if (std::strcmp(variant, "lilygo-t-embed") == 0)
    return CatalogBoardLilygoTEmbed;
  return CatalogBoardNone;
}

bool parseVariants(const cJSON* project, std::uint8_t& mask) {
  const cJSON* variants = member(project, "variants");
  if (!cJSON_IsArray(variants) || cJSON_GetArraySize(variants) < 1 ||
      cJSON_GetArraySize(variants) > 3) return false;
  mask = CatalogBoardNone;
  for (const cJSON* item = variants->child; item != nullptr; item = item->next) {
    if (!cJSON_IsString(item) || item->valuestring == nullptr) return false;
    const auto bit = boardBit(item->valuestring);
    if (bit == CatalogBoardNone || (mask & bit) != 0U) return false;
    mask = static_cast<std::uint8_t>(mask | bit);
  }
  return mask != CatalogBoardNone;
}

bool parseAsset(const cJSON* asset, std::uint8_t& bit, std::string& url,
                std::uint32_t& size, std::string& sha) {
  std::string variant;
  if (!hasOnlyKeys(asset, {"variant", "url", "size", "sha256"}) ||
      !requiredString(asset, "variant", variant, 32U)) return false;
  bit = boardBit(variant.c_str());
  return bit != CatalogBoardNone &&
         requiredString(asset, "url", url, kMaximumTextBytes) &&
         requiredInteger(asset, "size", 4U, CatalogRepository::kMaxImageBytes,
                         size) &&
         (size & 3U) == 0U &&
         requiredString(asset, "sha256", sha, 64U) &&
         CatalogRepository::validHttpsUrl(url) &&
         CatalogRepository::validSha256(sha);
}

bool parseProject(const cJSON* project, std::uint8_t target_board_mask,
                  CatalogProjectEntry& entry) {
  if (!hasOnlyKeys(project, {
      "id", "name", "maintainer", "description", "priority", "featured",
      "channel", "status", "repository_url", "release_url", "notes_url",
      "published_at", "version", "variants", "ota_generation",
      "installer_protocol_min", "installer_protocol_max", "assets",
      "usb_reason", "availability_note"})) return false;

  auto& summary = entry.summary;
  auto& details = entry.details;
  std::uint32_t priority = 0;
  if (!requiredString(project, "id", summary.id, 31U) ||
      !validProjectId(summary.id) ||
      !requiredString(project, "name", summary.name, 48U) ||
      !requiredString(project, "maintainer", details.maintainer, 64U) ||
      !requiredString(project, "description", details.description, 180U, true) ||
      !requiredInteger(project, "priority", 0U, 1000U, priority) ||
      !parseVariants(project, summary.board_mask) ||
      !optionalBoolean(project, "featured", false, summary.featured) ||
      !optionalString(project, "repository_url", details.repository_url, 512U) ||
      !optionalString(project, "release_url", details.release_url, 512U) ||
      !optionalString(project, "notes_url", details.notes_url, 512U) ||
      !optionalString(project, "version", summary.version, 24U) ||
      !optionalString(project, "usb_reason", details.usb_reason, 160U) ||
      !optionalString(project, "availability_note", details.availability_note, 240U))
    return false;

  summary.priority = static_cast<std::uint16_t>(priority);
  if ((!details.repository_url.empty() &&
       !CatalogRepository::validHttpsUrl(details.repository_url)) ||
      (!details.release_url.empty() &&
       !CatalogRepository::validHttpsUrl(details.release_url)) ||
      (!details.notes_url.empty() &&
       !CatalogRepository::validHttpsUrl(details.notes_url))) return false;

  const cJSON* channel = member(project, "channel");
  if (channel != nullptr &&
      (!cJSON_IsString(channel) || channel->valuestring == nullptr ||
       (std::strcmp(channel->valuestring, "stable") != 0 &&
        std::strcmp(channel->valuestring, "beta") != 0 &&
        std::strcmp(channel->valuestring, "development") != 0 &&
        std::strcmp(channel->valuestring, "legacy") != 0))) return false;

  const cJSON* status = member(project, "status");
  if (!cJSON_IsString(status) || status->valuestring == nullptr) return false;
  const bool installable = std::strcmp(status->valuestring, "installable") == 0;
  summary.usb_only = std::strcmp(status->valuestring, "usb-only") == 0;
  if (!installable && !summary.usb_only &&
      std::strcmp(status->valuestring, "info-only") != 0) return false;

  if (member(project, "published_at") != nullptr) {
    std::string published;
    if (!requiredString(project, "published_at", published, 40U) ||
        !validDateTime(published)) return false;
  }

  std::uint8_t seen = CatalogBoardNone;
  const cJSON* assets = member(project, "assets");
  if (assets != nullptr) {
    if (!cJSON_IsArray(assets) || cJSON_GetArraySize(assets) < 1 ||
        cJSON_GetArraySize(assets) > 3) return false;
    for (const cJSON* asset = assets->child; asset != nullptr; asset = asset->next) {
      std::uint8_t bit = CatalogBoardNone;
      std::string url, sha;
      std::uint32_t size = 0;
      if (!parseAsset(asset, bit, url, size, sha) || (seen & bit) != 0U)
        return false;
      seen = static_cast<std::uint8_t>(seen | bit);
    }
    if ((seen & ~summary.board_mask) != 0U) return false;
  }

  if (!installable) {
    summary.installable = false;
    return true;
  }

  std::uint32_t ota_generation = 0;
  std::uint32_t protocol_min = 0;
  std::uint32_t protocol_max = 0;
  if (summary.version.empty() || details.repository_url.empty() ||
      details.release_url.empty() ||
      !CatalogRepository::validHttpsUrl(details.repository_url) ||
      !CatalogRepository::validHttpsUrl(details.release_url) ||
      !requiredInteger(project, "ota_generation", 1U, 255U, ota_generation) ||
      !requiredInteger(project, "installer_protocol_min", 1U, 65535U,
                       protocol_min) ||
      !requiredInteger(project, "installer_protocol_max", 1U, 65535U,
                       protocol_max) || protocol_min > protocol_max ||
      assets == nullptr) return false;

  const std::uint8_t declared_board_mask = summary.board_mask;
  bool selected = false;
  for (const cJSON* asset = assets->child; asset != nullptr; asset = asset->next) {
    std::uint8_t bit = CatalogBoardNone;
    std::string url, sha;
    std::uint32_t size = 0;
    if (!parseAsset(asset, bit, url, size, sha)) return false;
    if (!selected && (target_board_mask & bit) != 0U) {
      details.release_url = std::move(url);
      details.image_sha256 = std::move(sha);
      summary.image_size = size;
      summary.board_mask = bit;
      selected = true;
    }
  }
  if (seen != declared_board_mask) return false;
  summary.installable = selected;
  if (!selected) {
    summary.image_size = 0;
    details.image_sha256.clear();
  }
  return true;
}
}  // namespace

bool EspIdfCatalogDocumentDecoder::decode(
    const std::vector<std::uint8_t>& document,
    std::vector<CatalogProjectEntry>& entries,
    std::uint64_t& catalog_sequence) {
  entries.clear();
  catalog_sequence=0U;
  if (document.empty() || document.size() > 256U * 1024U ||
      !safeJsonNesting(document.data(), document.size()) ||
      target_board_mask_ == CatalogBoardNone ||
      (target_board_mask_ & ~CatalogRepository::kKnownBoardMask) != 0U)
    return false;

  const char* input = reinterpret_cast<const char*>(document.data());
  const char* parse_end = nullptr;
  const cJSON* root = cJSON_ParseWithLengthOpts(
      input, document.size(), &parse_end, 0);
  if (root == nullptr || parse_end == nullptr) {
    cJSON_Delete(const_cast<cJSON*>(root));
    return false;
  }
  while (parse_end < input + document.size() &&
         (*parse_end == 0x20 || *parse_end == 0x09 ||
          *parse_end == 0x0d || *parse_end == 0x0a)) ++parse_end;
  if (parse_end != input + document.size()) {
    cJSON_Delete(const_cast<cJSON*>(root));
    return false;
  }

  bool valid = hasOnlyKeys(root, {"schema_version", "catalog_sequence", "generated_at", "projects"});
  std::uint32_t schema_version = 0;
  std::string generated_at;
  const cJSON* projects = member(root, "projects");
  valid = valid && requiredInteger(root, "schema_version", 2U, 2U, schema_version) &&
          requiredUint64String(root, "catalog_sequence", catalog_sequence) &&
          requiredString(root, "generated_at", generated_at, 40U) &&
          validDateTime(generated_at) &&
          cJSON_IsArray(projects) &&
          cJSON_GetArraySize(projects) <=
              static_cast<int>(CatalogRepository::kMaxProjects);
  if (valid) {
    entries.reserve(static_cast<std::size_t>(cJSON_GetArraySize(projects)));
    for (const cJSON* project = projects->child;
         project != nullptr && valid; project = project->next) {
      CatalogProjectEntry entry;
      valid = parseProject(project, target_board_mask_, entry);
      if (valid) entries.push_back(std::move(entry));
    }
  }
  cJSON_Delete(const_cast<cJSON*>(root));
  if (!valid || !CatalogRepository::validateDocument(entries)) {
    entries.clear();
    catalog_sequence=0U;
    return false;
  }
  return true;
}

MbedTlsCatalogSignatureVerifier::MbedTlsCatalogSignatureVerifier(
    std::string_view public_key_pem)
    : public_key_pem_(public_key_pem) {}

bool MbedTlsCatalogSignatureVerifier::verify(
    const std::vector<std::uint8_t>& document,
    const std::vector<std::uint8_t>& signature,
    std::array<std::uint8_t, 32>& document_sha256) {
  document_sha256.fill(0U);
  if (public_key_pem_.empty() || document.empty() || signature.empty())
    return false;

  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  const int parsed = mbedtls_pk_parse_public_key(
      &key, reinterpret_cast<const unsigned char*>(public_key_pem_.data()),
      public_key_pem_.size() + 1U);
  if (parsed != 0) {
    mbedtls_pk_free(&key);
    return false;
  }

  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  unsigned char digest[32]{};
  const int hashed = md == nullptr ? -1 :
      mbedtls_md(md, document.data(), document.size(), digest);
  if (hashed == 0)
    for (std::size_t i=0;i<document_sha256.size();++i) document_sha256[i]=digest[i];
  // The catalog trust policy is deliberately RSA-3072+ only. Do not
  // silently widen the accepted key types or allow weak RSA keys merely
  // because the generic Mbed TLS parser can load them.
  const bool trusted_key = mbedtls_pk_can_do(&key, MBEDTLS_PK_RSA) &&
                           mbedtls_pk_get_bitlen(&key) >= 3072U;
  const int verified = (hashed == 0 && trusted_key)
      ? mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest, sizeof(digest),
                          signature.data(), signature.size())
      : -1;
  mbedtls_pk_free(&key);
  return verified == 0;
}

}  // namespace amir::boot_hub
