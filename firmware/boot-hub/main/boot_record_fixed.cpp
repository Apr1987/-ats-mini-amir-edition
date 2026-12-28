#include "boot_record_fixed.hpp"

#include <algorithm>
#include <type_traits>

namespace amir::boot_hub {
namespace {
constexpr std::array<std::uint8_t, 4> kFixedMagic{{'A', 'B', 'H', '1'}};
constexpr std::size_t kFixedFaultCountOffset = 208;
constexpr std::size_t kFixedCrcOffset = 212;
constexpr std::uint16_t kFixedSchema = 1;

static_assert(std::is_trivially_copyable<FixedBootRecord>::value,
              "Bootloader record must remain trivially copyable");

void put16(std::uint8_t* out, std::uint16_t value) noexcept {
  out[0] = static_cast<std::uint8_t>(value);
  out[1] = static_cast<std::uint8_t>(value >> 8);
}
void put32(std::uint8_t* out, std::uint32_t value) noexcept {
  for (unsigned i = 0; i < 4; ++i)
    out[i] = static_cast<std::uint8_t>(value >> (8u * i));
}
void put64(std::uint8_t* out, std::uint64_t value) noexcept {
  for (unsigned i = 0; i < 8; ++i)
    out[i] = static_cast<std::uint8_t>(value >> (8u * i));
}
std::uint16_t get16(const std::uint8_t* in) noexcept {
  return static_cast<std::uint16_t>(in[0]) |
         static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[1]) << 8);
}
std::uint32_t get32(const std::uint8_t* in) noexcept {
  std::uint32_t value = 0;
  for (unsigned i = 0; i < 4; ++i)
    value |= static_cast<std::uint32_t>(in[i]) << (8u * i);
  return value;
}
std::uint64_t get64(const std::uint8_t* in) noexcept {
  std::uint64_t value = 0;
  for (unsigned i = 0; i < 8; ++i)
    value |= static_cast<std::uint64_t>(in[i]) << (8u * i);
  return value;
}
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
  }
  return ~crc;
}
bool idLength(const std::array<char, kProjectIdCapacity>& id,
              std::size_t& length) noexcept {
  length = 0;
  while (length < id.size() && id[length] != '\0') {
    const auto c = static_cast<unsigned char>(id[length]);
    const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    const bool digit = c >= '0' && c <= '9';
    if (!alpha && !digit && c != '.' && c != '_' && c != '-') return false;
    ++length;
  }
  return length < id.size();
}
void putId(std::uint8_t* out,
           const std::array<char, kProjectIdCapacity>& id) noexcept {
  std::size_t length = 0;
  (void)idLength(id, length);
  std::fill(out, out + kProjectIdCapacity, 0);
  for (std::size_t i = 0; i < length; ++i)
    out[i] = static_cast<std::uint8_t>(id[i]);
}
bool getId(const std::uint8_t* in,
           std::array<char, kProjectIdCapacity>& out) noexcept {
  out.fill('\0');
  std::size_t length = 0;
  while (length < kProjectIdCapacity && in[length] != 0) {
    const auto c = in[length];
    const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    const bool digit = c >= '0' && c <= '9';
    if (!alpha && !digit && c != '.' && c != '_' && c != '-') return false;
    out[length] = static_cast<char>(c);
    ++length;
  }
  return length < kProjectIdCapacity;
}
bool equalId(const std::array<char, kProjectIdCapacity>& a,
             const std::array<char, kProjectIdCapacity>& b) noexcept {
  return a == b;
}
bool equalRecord(const FixedBootRecord& a, const FixedBootRecord& b) noexcept {
  return a.sequence == b.sequence &&
         equalId(a.preferred_project_id, b.preferred_project_id) &&
         equalId(a.last_known_good_project_id, b.last_known_good_project_id) &&
         equalId(a.launch_request_project_id, b.launch_request_project_id) &&
         equalId(a.running_project_id, b.running_project_id) &&
         a.consecutive_fault_count == b.consecutive_fault_count &&
         equalId(a.fault_project_id, b.fault_project_id) &&
         equalId(a.unhealthy_project_id, b.unhealthy_project_id);
}
}  // namespace

bool encodeFixedBootRecord(
    const FixedBootRecord& r,
    std::array<std::uint8_t, kBootRecordSize>& out) noexcept {
  std::size_t ignored = 0;
  if (!idLength(r.preferred_project_id, ignored) ||
      !idLength(r.last_known_good_project_id, ignored) ||
      !idLength(r.launch_request_project_id, ignored) ||
      !idLength(r.running_project_id, ignored) ||
      !idLength(r.fault_project_id, ignored) ||
      !idLength(r.unhealthy_project_id, ignored)) return false;

  out.fill(0);
  std::copy(kFixedMagic.begin(), kFixedMagic.end(), out.begin());
  put16(out.data() + 4, kFixedSchema);
  put16(out.data() + 6, static_cast<std::uint16_t>(kBootRecordSize));
  put64(out.data() + 8, r.sequence);
  putId(out.data() + 16, r.preferred_project_id);
  putId(out.data() + 48, r.last_known_good_project_id);
  putId(out.data() + 80, r.launch_request_project_id);
  putId(out.data() + 112, r.running_project_id);
  putId(out.data() + 144, r.fault_project_id);
  putId(out.data() + 176, r.unhealthy_project_id);
  put32(out.data() + kFixedFaultCountOffset, r.consecutive_fault_count);
  put32(out.data() + kFixedCrcOffset, crc32(out.data(), kFixedCrcOffset));
  return true;
}

DecodedFixedBootRecord decodeFixedBootRecord(
    const std::uint8_t* bytes, std::size_t size) noexcept {
  DecodedFixedBootRecord result{};
  if (bytes == nullptr || size != kBootRecordSize) return result;
  if (!std::equal(kFixedMagic.begin(), kFixedMagic.end(), bytes)) {
    result.status = FixedRecordStatus::BadMagic;
    return result;
  }
  if (get16(bytes + 4) != kFixedSchema ||
      get16(bytes + 6) != kBootRecordSize) {
    result.status = FixedRecordStatus::UnsupportedSchema;
    return result;
  }
  if (get32(bytes + kFixedCrcOffset) != crc32(bytes, kFixedCrcOffset)) {
    result.status = FixedRecordStatus::BadCrc;
    return result;
  }
  auto& r = result.record;
  r.sequence = get64(bytes + 8);
  if (!getId(bytes + 16, r.preferred_project_id) ||
      !getId(bytes + 48, r.last_known_good_project_id) ||
      !getId(bytes + 80, r.launch_request_project_id) ||
      !getId(bytes + 112, r.running_project_id) ||
      !getId(bytes + 144, r.fault_project_id) ||
      !getId(bytes + 176, r.unhealthy_project_id)) {
    result.status = FixedRecordStatus::InvalidField;
    return result;
  }
  r.consecutive_fault_count = get32(bytes + kFixedFaultCountOffset);
  result.status = FixedRecordStatus::Valid;
  return result;
}

FixedRecordChoice chooseFixedBootRecord(
    const DecodedFixedBootRecord& a,
    const DecodedFixedBootRecord& b) noexcept {
  const bool av = a.status == FixedRecordStatus::Valid;
  const bool bv = b.status == FixedRecordStatus::Valid;
  if (av && !bv) return FixedRecordChoice::First;
  if (!av && bv) return FixedRecordChoice::Second;
  if (!av && !bv) return FixedRecordChoice::None;
  const std::uint64_t delta = a.record.sequence - b.record.sequence;
  if (delta == 0)
    return equalRecord(a.record, b.record) ? FixedRecordChoice::First
                                           : FixedRecordChoice::None;
  if (delta == (std::uint64_t{1} << 63)) return FixedRecordChoice::None;
  return delta < (std::uint64_t{1} << 63) ? FixedRecordChoice::First
                                          : FixedRecordChoice::Second;
}

}  // namespace amir::boot_hub
