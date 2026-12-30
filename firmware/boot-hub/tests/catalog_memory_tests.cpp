#include "ui_controller.hpp"

#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

namespace {
struct alignas(std::max_align_t) AllocationHeader {
  std::size_t size;
};

std::size_t live_bytes = 0;
std::size_t peak_bytes = 0;
std::size_t allocation_count = 0;

void reset_peak() {
  peak_bytes = live_bytes;
  allocation_count = 0;
}

amir::boot_hub::ProjectInfo make_project(int index, bool featured) {
  amir::boot_hub::ProjectInfo project;
  project.id = "catalog-project-" + std::to_string(index);
  project.name = "Shortwave Receiver Project " + std::to_string(index);
  project.version = "2.0.0";
  project.board = amir::boot_hub::BoardVariant::Ospi;
  project.installable = true;
  project.featured = featured;
  project.status = "Signature verified";
  return project;
}

amir::boot_hub::CatalogProjectSummary make_summary(int index, bool featured) {
  amir::boot_hub::CatalogProjectSummary project;
  project.id = "catalog-project-" + std::to_string(index);
  project.name = "Shortwave Receiver Project " + std::to_string(index);
  project.version = "2.0.0";
  project.board_mask = amir::boot_hub::CatalogBoardOspi;
  project.installable = true;
  project.featured = featured;
  return project;
}
}  // namespace

void* operator new(std::size_t size) {
  const std::size_t actual = size == 0 ? 1 : size;
  auto* header = static_cast<AllocationHeader*>(
      std::malloc(sizeof(AllocationHeader) + actual));
  if (header == nullptr) throw std::bad_alloc();
  header->size = actual;
  live_bytes += actual;
  ++allocation_count;
  if (live_bytes > peak_bytes) peak_bytes = live_bytes;
  return header + 1;
}

void* operator new[](std::size_t size) { return ::operator new(size); }

void operator delete(void* pointer) noexcept {
  if (pointer == nullptr) return;
  auto* header = static_cast<AllocationHeader*>(pointer) - 1;
  live_bytes -= header->size;
  std::free(header);
}

void operator delete[](void* pointer) noexcept { ::operator delete(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { ::operator delete(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { ::operator delete(pointer); }

int main() {
  using namespace amir::boot_hub;
  UiController controller(BoardVariant::Ospi);
  std::vector<ProjectInfo> projects;
  projects.reserve(1000);
  for (int i = 0; i < 1000; ++i) projects.push_back(make_project(i, i % 97 == 0));

  reset_peak();
  controller.setCatalogProjects(std::move(projects));
  controller.rotate(1);
  controller.shortPress();
  const UiSnapshot snapshot = controller.snapshot();

  assert(snapshot.page == Page::Catalog);
  assert(snapshot.total_rows == 1000);
  assert(snapshot.rows.size() == 5);

  const std::size_t incremental_peak = peak_bytes;
  const std::size_t incremental_live = live_bytes;
  std::printf("catalog_projects=1000\n"
              "tracked_peak_bytes=%zu\n"
              "tracked_live_bytes=%zu\n"
              "tracked_allocations=%zu\n",
              incremental_peak, incremental_live, allocation_count);

  // Host-side guardrail, not a claim about ESP32 heap usage.
  assert(incremental_peak < 512U * 1024U);

  // Already-grouped catalog input must not allocate during ingestion.
  UiController preordered(BoardVariant::Ospi);
  std::vector<CatalogProjectSummary> ordered;
  ordered.reserve(1000);
  for (int i = 0; i < 1000; ++i)
    ordered.push_back(make_summary(i, i < 25));
  reset_peak();
  preordered.setCatalogSummaries(std::move(ordered));
  assert(allocation_count == 0);
  std::printf("preordered_ingest_allocations=%zu\\n", allocation_count);

  return 0;
}
