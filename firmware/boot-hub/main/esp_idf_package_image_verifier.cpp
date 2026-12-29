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

OperationResult MbedTlsCatalogBoundImageVerifier::verify(
    const PackageManifest& package,
    const std::vector<std::uint8_t>& image) {
  if (package.image_size == 0U || image.size() != package.image_size ||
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
