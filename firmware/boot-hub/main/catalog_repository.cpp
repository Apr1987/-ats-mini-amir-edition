#include "catalog_repository.hpp"

#include <algorithm>
#include <utility>

namespace amir::boot_hub {
namespace {

bool validId(std::string_view value) {
  if (value.size() < 2 || value.size() > 31) return false;
  for (std::size_t i = 0; i < value.size(); ++i) {
    const char ch = value[i];
    const bool alpha = ch >= 'a' && ch <= 'z';
    const bool digit = ch >= '0' && ch <= '9';
    if (!(alpha || digit || (ch == '-' && i > 0))) return false;
  }
  return value.back() != '-';
}

bool validHttpsUrlImpl(std::string_view value) {
  constexpr std::string_view prefix = "https://";
  if (value.size() <= prefix.size() ||
      value.substr(0, prefix.size()) != prefix) return false;
  const auto end = value.find_first_of("/?#", prefix.size());
  const auto authority = value.substr(
      prefix.size(), end == std::string_view::npos
                         ? value.size() - prefix.size()
                         : end - prefix.size());
  if (authority.empty() || authority.find('@') != std::string_view::npos ||
      authority.find('\\') != std::string_view::npos) return false;
  const auto colon = authority.rfind(':');
  const auto host = colon == std::string_view::npos
                        ? authority : authority.substr(0, colon);
  if (host.empty() || host.front() == '.' || host.back() == '.') return false;
  bool label_start = true;
  char previous = '\0';
  for (const unsigned char ch : host) {
    if (ch == '.') {
      if (label_start || previous == '-') return false;
      label_start = true;
      previous = '.';
      continue;
    }
    const bool allowed = (ch >= 'a' && ch <= 'z') ||
                         (ch >= 'A' && ch <= 'Z') ||
                         (ch >= '0' && ch <= '9') || ch == '-';
    if (!allowed || (label_start && ch == '-')) return false;
    label_start = false;
    previous = static_cast<char>(ch);
  }
  if (previous == '-') return false;
  if (colon != std::string_view::npos) {
    const auto port = authority.substr(colon + 1);
    if (port.empty()) return false;
    unsigned value = 0;
    for (const char ch : port) {
      if (ch < '0' || ch > '9') return false;
      const unsigned digit = static_cast<unsigned>(ch - '0');
      if (value > (65535U - digit) / 10U) return false;
      value = value * 10U + digit;
    }
    if (value == 0) return false;
  }
  for (const unsigned char ch : value) {
    if (ch <= 0x20U || ch == 0x7fU) return false;
  }
  return true;
}

bool validSha256Impl(std::string_view value) {
  if (value.size() != 64) return false;
  for (const char ch : value) {
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
          (ch >= 'A' && ch <= 'F'))) return false;
  }
  return true;
}

}  // namespace

bool CatalogRepository::validHttpsUrl(std::string_view value) {
  return validHttpsUrlImpl(value);
}

bool CatalogRepository::validSha256(std::string_view value) {
  return validSha256Impl(value);
}

bool CatalogRepository::validateDocument(
    const std::vector<CatalogProjectEntry>& entries, std::string* reason) {
  const auto fail = [reason](const char* message) {
    if (reason != nullptr) *reason = message;
    return false;
  };
  if (reason != nullptr) reason->clear();
  if (entries.size() > kMaxProjects) return fail("Catalog project limit exceeded.");

  for (std::size_t i = 0; i < entries.size(); ++i) {
    const auto& entry = entries[i];
    const auto& summary = entry.summary;
    const auto& details = entry.details;
    if (!validId(summary.id)) return fail("Catalog project ID is invalid.");
    for (std::size_t j = 0; j < i; ++j) {
      if (entries[j].summary.id == summary.id)
        return fail("Catalog contains a duplicate project ID.");
    }
    if (summary.name.empty() || summary.name.size() > 48 ||
        summary.version.size() > 24 || details.maintainer.empty() ||
        details.maintainer.size() > 64 || details.description.size() > 180)
      return fail("Catalog project identity or maintainer exceeds its bounds.");
    if ((summary.board_mask & ~kKnownBoardMask) != 0)
      return fail("Catalog contains an unknown board compatibility bit.");
    if (summary.priority > 1000U)
      return fail("Catalog priority is outside the supported range.");
    if (summary.installable && summary.usb_only)
      return fail("Catalog entry cannot be both installable and USB-only.");
    if (details.repository_url.size() > 512 || details.release_url.size() > 512 ||
        details.notes_url.size() > 512 || details.image_sha256.size() > 64)
      return fail("Catalog URL or digest exceeds its storage bound.");
    if (summary.installable) {
      if (summary.image_size < 4U || summary.image_size > kMaxImageBytes ||
          (summary.image_size & 3U) != 0U)
        return fail("Installable image size is outside the supported range.");
      if (summary.board_mask == CatalogBoardNone)
        return fail("Installable project has no compatible board.");
      if (summary.version.empty() || !validHttpsUrl(details.repository_url) ||
          !validHttpsUrl(details.release_url) ||
          !validSha256(details.image_sha256))
        return fail("Installable project release metadata is incomplete or invalid.");
    }
    if (details.maintainer.size() > 64 || details.description.size() > 180 ||
        details.availability_note.size() > 240 || details.usb_reason.size() > 160)
      return fail("Catalog project details exceed their bounds.");
    if ((!details.repository_url.empty() && !validHttpsUrl(details.repository_url)) ||
        (!details.release_url.empty() && !validHttpsUrl(details.release_url)) ||
        (!details.notes_url.empty() && !validHttpsUrl(details.notes_url)))
      return fail("Catalog contains an invalid HTTPS information URL.");
    if (!details.image_sha256.empty() && !validSha256(details.image_sha256))
      return fail("Catalog contains an invalid optional image digest.");
  }
  return true;
}

bool CatalogRepository::replaceDocument(
    std::vector<CatalogProjectEntry> entries) {
  if (!validateDocument(entries)) return false;
  std::vector<CatalogProjectSummary> summaries;
  std::vector<CatalogProjectDetails> details;
  summaries.reserve(entries.size());
  details.reserve(entries.size());
  for (auto& entry : entries) {
    summaries.push_back(std::move(entry.summary));
    details.push_back(std::move(entry.details));
  }
  summaries_ = std::move(summaries);
  details_ = std::move(details);
  sortFeaturedFirst();
  ++generation_;
  return true;
}

void CatalogRepository::replace(
    std::vector<CatalogProjectSummary> summaries) {
  summaries_ = std::move(summaries);
  details_.clear();
  sortFeaturedFirst();
  ++generation_;
}

void CatalogRepository::sortFeaturedFirst() {
  if (summaries_.size() < 2U) return;

  // Preserve the allocation-free fast path for already ordered catalog input.
  // This matters on the device's small internal heap during routine refreshes.
  bool already_ordered = true;
  for (std::size_t i = 1; i < summaries_.size(); ++i) {
    const auto& previous = summaries_[i - 1U];
    const auto& current = summaries_[i];
    if ((!previous.featured && current.featured) ||
        (previous.featured == current.featured &&
         previous.priority < current.priority)) {
      already_ordered = false;
      break;
    }
  }
  if (already_ordered) return;

  std::vector<std::size_t> order(summaries_.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [this](std::size_t a, std::size_t b) {
    const auto& left = summaries_[a];
    const auto& right = summaries_[b];
    if (left.featured != right.featured) return left.featured;
    return left.priority > right.priority;
  });

  bool unchanged = true;
  for (std::size_t i = 0; i < order.size(); ++i) {
    if (order[i] != i) { unchanged = false; break; }
  }
  if (unchanged) return;

  std::vector<CatalogProjectSummary> sorted_summaries;
  std::vector<CatalogProjectDetails> sorted_details;
  sorted_summaries.reserve(summaries_.size());
  sorted_details.reserve(details_.size());
  for (const auto index : order) {
    sorted_summaries.push_back(std::move(summaries_[index]));
    if (index < details_.size()) sorted_details.push_back(std::move(details_[index]));
  }
  summaries_ = std::move(sorted_summaries);
  details_ = std::move(sorted_details);
}

std::size_t CatalogRepository::indexOf(
    std::string_view project_id) const noexcept {
  for (std::size_t i = 0; i < summaries_.size(); ++i) {
    if (summaries_[i].id == project_id) return i;
  }
  return static_cast<std::size_t>(-1);
}

void CatalogRepository::clear() {
  summaries_.clear();
  details_.clear();
  summaries_.shrink_to_fit();
  details_.shrink_to_fit();
  ++generation_;
}

const CatalogProjectSummary* CatalogRepository::at(
    std::size_t index) const noexcept {
  return index < summaries_.size() ? &summaries_[index] : nullptr;
}

const CatalogProjectSummary* CatalogRepository::find(
    std::string_view project_id) const noexcept {
  if (project_id.empty()) return nullptr;
  for (const auto& summary : summaries_) {
    if (summary.id == project_id) return &summary;
  }
  return nullptr;
}

bool CatalogRepository::load(std::string_view project_id,
                             CatalogProjectDetails& output) {
  output = {};
  const auto index = indexOf(project_id);
  if (index == static_cast<std::size_t>(-1) || index >= details_.size())
    return false;
  output = details_[index];
  return true;
}

bool CatalogRepository::loadDetails(
    std::string_view project_id, ICatalogDetailsProvider& provider,
    CatalogProjectDetails& output) const {
  output = {};
  if (find(project_id) == nullptr) return false;
  if (provider.load(project_id, output)) return true;
  output = {};
  return false;
}

}  // namespace amir::boot_hub
