#include "esp_idf_package_image_verifier.hpp"

#include "catalog_repository.hpp"
#include "mbedtls/md.h"

#include <array>
#include <cstdint>

namespace amir::boot_hub {
namespace {

int hexNibble(char value) noexcept {
  if (value >= '0' && value <= '9') return value - '0';
  if (value >= 'a' && value <= 'f') return value - 'a' + 10;
  if (value >= 'A' && value <= 'F') return value - 'A' + 10;
  return -1;
}

}  // namespace

MbedTlsCatalogBoundImageVerifier::~MbedTlsCatalogBoundImageVerifier() {
  if (initialized_) mbedtls_md_free(&context_);
}

OperationResult MbedTlsCatalogBoundImageVerifier::begin(
    const PackageManifest& package) {
  if (active_) return {OperationCode::Busy, "A package digest is already active."};
  if (package.image_size < 4U ||
      package.image_size > CatalogRepository::kMaxImageBytes ||
      (package.image_size & 3U) != 0U ||
      !CatalogRepository::validSha256(package.image_sha256))
    return {OperationCode::InvalidPackage, "Invalid package digest metadata."};
  if (!initialized_) {
    mbedtls_md_init(&context_);
    initialized_ = true;
  } else {
    mbedtls_md_free(&context_);
    mbedtls_md_init(&context_);
  }
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (md == nullptr || mbedtls_md_setup(&context_, md, 0) != 0 ||
      mbedtls_md_starts(&context_) != 0) {
    mbedtls_md_free(&context_);
    initialized_ = false;
    return {OperationCode::VerificationFailed, "Unable to initialize SHA-256."};
  }
  expected_digest_ = package.image_sha256;
  expected_size_ = package.image_size;
  received_size_ = 0U;
  active_ = true;
  return {OperationCode::Ok, "Streaming SHA-256 started."};
}

OperationResult MbedTlsCatalogBoundImageVerifier::update(
    const std::uint8_t* bytes, std::size_t size) {
  if (!active_)
    return {OperationCode::Unsupported, "No streaming digest is active."};
  if (bytes == nullptr || size == 0U || received_size_ > expected_size_ ||
      size > static_cast<std::size_t>(expected_size_ - received_size_)) {
    abort();
    return {OperationCode::InvalidPackage,
            "Streaming digest update is empty or exceeds the declared image size."};
  }
  if (mbedtls_md_update(&context_, bytes, size) != 0) {
    abort();
    return {OperationCode::VerificationFailed, "SHA-256 update failed."};
  }
  received_size_ += static_cast<std::uint32_t>(size);
  return {OperationCode::Ok, "Digest chunk accepted."};
}

OperationResult MbedTlsCatalogBoundImageVerifier::finish() {
  if (!active_) return {OperationCode::Unsupported, "No streaming digest is active."};
  if (received_size_ != expected_size_) {
    abort();
    return {OperationCode::InvalidPackage,
            "Streamed image length does not match the declared image size."};
  }
  std::array<unsigned char, 32> digest{};
  const int status = mbedtls_md_finish(&context_, digest.data());
  active_ = false;
  mbedtls_md_free(&context_);
  initialized_ = false;
  expected_size_ = 0U;
  received_size_ = 0U;
  if (status != 0) {
    expected_digest_.clear();
    return {OperationCode::VerificationFailed, "SHA-256 finalization failed."};
  }
  std::uint8_t difference = 0;
  for (std::size_t i = 0; i < digest.size(); ++i) {
    const int high = hexNibble(expected_digest_[i * 2U]);
    const int low = hexNibble(expected_digest_[i * 2U + 1U]);
    if (high < 0 || low < 0)
      return {OperationCode::InvalidPackage, "Catalog SHA-256 is not hexadecimal."};
    const auto expected = static_cast<std::uint8_t>((high << 4) | low);
    difference = static_cast<std::uint8_t>(
        difference | static_cast<std::uint8_t>(digest[i] ^ expected));
  }
  expected_digest_.clear();
  if (difference != 0U)
    return {OperationCode::VerificationFailed,
            "Streamed package SHA-256 does not match the signed catalog."};
  return {OperationCode::Ok, "Streamed package SHA-256 verified."};
}

void MbedTlsCatalogBoundImageVerifier::abort() noexcept {
  if (initialized_) {
    mbedtls_md_free(&context_);
    initialized_ = false;
  }
  active_ = false;
  expected_size_ = 0U;
  received_size_ = 0U;
  expected_digest_.clear();
}

OperationResult MbedTlsCatalogBoundImageVerifier::verify(
    const PackageManifest& package,
    const std::vector<std::uint8_t>& image) {
  if (package.image_size < 4U ||
      package.image_size > CatalogRepository::kMaxImageBytes ||
      (package.image_size & 3U) != 0U ||
      image.size() != package.image_size ||
      !CatalogRepository::validSha256(package.image_sha256)) {
    return {OperationCode::InvalidPackage,
            "Package size or catalog SHA-256 metadata is invalid."};
  }

  const mbedtls_md_info_t* md =
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (md == nullptr) {
    return {OperationCode::VerificationFailed,
            "SHA-256 is unavailable in the configured crypto library."};
  }

  std::array<unsigned char, 32> digest{};
  if (mbedtls_md(md, image.data(), image.size(), digest.data()) != 0) {
    return {OperationCode::VerificationFailed,
            "Unable to calculate the package SHA-256 digest."};
  }

  std::uint8_t difference = 0;
  for (std::size_t i = 0; i < digest.size(); ++i) {
    const int high = hexNibble(package.image_sha256[i * 2U]);
    const int low = hexNibble(package.image_sha256[i * 2U + 1U]);
    if (high < 0 || low < 0) {
      return {OperationCode::InvalidPackage,
              "Catalog SHA-256 contains a non-hexadecimal character."};
    }
    const auto expected = static_cast<std::uint8_t>((high << 4) | low);
    difference = static_cast<std::uint8_t>(
        difference | static_cast<std::uint8_t>(digest[i] ^ expected));
  }

  if (difference != 0U) {
    return {OperationCode::VerificationFailed,
            "Downloaded package SHA-256 does not match the signed catalog."};
  }
  return {OperationCode::Ok,
          "Package SHA-256 matches the authenticated catalog digest."};
}

}  // namespace amir::boot_hub
