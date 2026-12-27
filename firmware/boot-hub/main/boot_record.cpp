#include "boot_record.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

namespace amir::boot_hub {
namespace {
constexpr std::array<std::uint8_t, 4> kMagic{{'A', 'B', 'H', '1'}};
constexpr std::size_t kHeaderSize = 16;
constexpr std::size_t kFaultCountOffset = 208;
constexpr std::size_t kCrcOffset = 212;

void put16(std::uint8_t* out, std::uint16_t value) {
  out[0] = static_cast<std::uint8_t>(value);
  out[1] = static_cast<std::uint8_t>(value >> 8);
}
void put32(std::uint8_t* out, std::uint32_t value) {
  for (unsigned i = 0; i < 4; ++i) out[i] = static_cast<std::uint8_t>(value >> (8 * i));
}
void put64(std::uint8_t* out, std::uint64_t value) {
  for (unsigned i = 0; i < 8; ++i) out[i] = static_cast<std::uint8_t>(value >> (8 * i));
}
std::uint16_t get16(const std::uint8_t* in) {
  return static_cast<std::uint16_t>(in[0]) |
         static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[1]) << 8);
}
std::uint32_t get32(const std::uint8_t* in) {
  std::uint32_t value = 0;
  for (unsigned i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(in[i]) << (8 * i);
  return value;
}
std::uint64_t get64(const std::uint8_t* in) {
  std::uint64_t value = 0;
  for (unsigned i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(in[i]) << (8 * i);
  return value;
}
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
  }
  return ~crc;
}
bool validId(const std::string& id) {
  if (id.size() >= kProjectIdCapacity) return false;
  return std::all_of(id.begin(), id.end(), [](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
  });
}
void putId(std::uint8_t* out, const std::string& id) {
  std::fill(out, out + kProjectIdCapacity, 0);
  std::copy(id.begin(), id.end(), out);
}
bool getId(const std::uint8_t* in, std::string& out) {
  const auto end = std::find(in, in + kProjectIdCapacity, 0);
  if (end == in + kProjectIdCapacity) return false;
  out.assign(reinterpret_cast<const char*>(in), static_cast<std::size_t>(end - in));
  return validId(out);
}
}  // namespace

std::array<std::uint8_t, kBootRecordSize> encodeBootRecord(const BootRecord& r) {
  if (!validId(r.preferred_project_id) || !validId(r.last_known_good_project_id) ||
      !validId(r.launch_request_project_id) || !validId(r.running_project_id) ||
      !validId(r.fault_project_id) || !validId(r.unhealthy_project_id))
    throw std::invalid_argument("Invalid project ID in boot record");
  std::array<std::uint8_t, kBootRecordSize> out{};
  std::copy(kMagic.begin(), kMagic.end(), out.begin());
  put16(out.data() + 4, kBootRecordSchema);
  put16(out.data() + 6, static_cast<std::uint16_t>(kBootRecordSize));
  put64(out.data() + 8, r.sequence);
  putId(out.data() + 16, r.preferred_project_id);
  putId(out.data() + 48, r.last_known_good_project_id);
  putId(out.data() + 80, r.launch_request_project_id);
  putId(out.data() + 112, r.running_project_id);
  put32(out.data() + kFaultCountOffset, r.consecutive_fault_count);
  putId(out.data() + 176, r.fault_project_id);
  putId(out.data() + 180, r.unhealthy_project_id); // replaced below with compact fixed field layout
  put32(out.data() + kCrcOffset, crc32(out.data(), kCrcOffset));
  return out;
}

DecodedBootRecord decodeBootRecord(const std::uint8_t* bytes, std::size_t size) {
  DecodedBootRecord result;
  if (bytes == nullptr || size != kBootRecordSize) return result;
  if (!std::equal(kMagic.begin(), kMagic.end(), bytes)) {
    result.status = RecordStatus::BadMagic;
    return result;
  }
  if (get16(bytes + 4) != kBootRecordSchema || get16(bytes + 6) != kBootRecordSize) {
    result.status = RecordStatus::UnsupportedSchema;
    return result;
  }
  if (get32(bytes + kCrcOffset) != crc32(bytes, kCrcOffset)) {
    result.status = RecordStatus::BadCrc;
    return result;
  }
  auto& r = result.record;
  r.sequence = get64(bytes + 8);
  if (!getId(bytes + 16, r.preferred_project_id) ||
      !getId(bytes + 48, r.last_known_good_project_id) ||
      !getId(bytes + 80, r.launch_request_project_id) ||
      !getId(bytes + 112, r.running_project_id)) {
    result.status = RecordStatus::InvalidField;
    return result;
  }
  r.consecutive_fault_count = get32(bytes + kFaultCountOffset);
  // Fault and unhealthy IDs occupy the final two 16-byte fields in schema v1.
  if (!getId(bytes + 176, r.fault_project_id) || !getId(bytes + 192, r.unhealthy_project_id)) {
    result.status = RecordStatus::InvalidField;
    return result;
  }
  result.status = RecordStatus::Valid;
  return result;
}

RecordChoice chooseBootRecord(const DecodedBootRecord& a, const DecodedBootRecord& b) {
  const bool av = a.status == RecordStatus::Valid;
  const bool bv = b.status == RecordStatus::Valid;
  if (av && !bv) return RecordChoice::First;
  if (!av && bv) return RecordChoice::Second;
  if (!av && !bv) return RecordChoice::None;
  const std::uint64_t delta = a.record.sequence - b.record.sequence;
  if (delta == 0) return a.record.preferred_project_id == b.record.preferred_project_id &&
                           a.record.last_known_good_project_id == b.record.last_known_good_project_id &&
                           a.record.launch_request_project_id == b.record.launch_request_project_id &&
                           a.record.running_project_id == b.record.running_project_id &&
                           a.record.consecutive_fault_count == b.record.consecutive_fault_count &&
                           a.record.fault_project_id == b.record.fault_project_id &&
                           a.record.unhealthy_project_id == b.record.unhealthy_project_id
                       ? RecordChoice::First : RecordChoice::None;
  if (delta == (std::uint64_t{1} << 63)) return RecordChoice::None;
  return delta < (std::uint64_t{1} << 63) ? RecordChoice::First : RecordChoice::Second;
}

}  // namespace amir::boot_hub
