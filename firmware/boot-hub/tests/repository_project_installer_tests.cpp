#include "repository_project_installer.hpp"

#include <cassert>
#include <iostream>
#include <map>

using namespace amir::boot_hub;

namespace {
class Projects final : public IProjectRepository {
 public:
  bool list(std::vector<InstalledProject>& out) const override { out = items; return true; }
  bool find(std::string_view id, InstalledProject& out) const override {
    for (const auto& p : items) if (p.identity.id == id) { out = p; return true; }
    return false;
  }
  std::vector<InstalledProject> items;
};
class Registry final : public IProjectRegistryWriter {
 public:
  explicit Registry(Projects& p) : projects(p) {}
  OperationResult add(const InstalledProject& p) override {
    projects.items.push_back(p); return {OperationCode::Ok, "added"};
  }
  OperationResult replace(const InstalledProject& p) override {
    for (auto& old : projects.items) if (old.identity.id == p.identity.id) {
      old = p; return {OperationCode::Ok, "replaced"};
    }
    return {OperationCode::NotFound, "missing"};
  }
  OperationResult remove(std::string_view id) override {
    for (auto it=projects.items.begin();it!=projects.items.end();++it)
      if (it->identity.id==id) { projects.items.erase(it); return {OperationCode::Ok,"removed"}; }
    return {OperationCode::NotFound,"missing"};
  }
  Projects& projects;
};
class Source final : public IPackageSource {
 public:
  OperationResult fetch(std::string_view, std::vector<std::uint8_t>& out) override {
    out = {1,2,3,4}; return {OperationCode::Ok,"downloaded"};
  }
};
class Verifier final : public IImageVerifier {
 public:
  OperationResult verify(const PackageManifest&, const std::vector<std::uint8_t>& image) override {
    return image.size()==4 ? OperationResult{OperationCode::Ok,"verified"}
                           : OperationResult{OperationCode::VerificationFailed,"bad"};
  }
};
class Images final : public IProjectImageStore {
 public:
  OperationResult reserve(std::string_view id,std::uint32_t size,std::uint32_t& offset,std::uint32_t& length) override {
    offset=next; length=size; next+=size; ids[std::string(id)]=offset;
    return {OperationCode::Ok,"reserved"};
  }
  OperationResult write(std::uint32_t,const std::vector<std::uint8_t>&) override { return {OperationCode::Ok,"written"}; }
  OperationResult release(std::string_view id) override {
    if (fail_release) return {OperationCode::StorageUnavailable,"release failed"};
    ids.erase(std::string(id)); return {OperationCode::Ok,"released"};
  }
  bool snapshot(StorageSnapshot& out) const override { out.total_bytes=4096; out.free_bytes=2048; return true; }
  std::uint32_t next=0;
  bool fail_release=false;
  std::map<std::string,std::uint32_t> ids;
};
PackageManifest pkg(std::string version) {
  PackageManifest p; p.identity.id="radio"; p.identity.name="Radio";
  p.identity.version=std::move(version); p.image_size=4; p.compatible_board_mask=0x01U;
  p.image_sha256=std::string(64, 'a'); p.package_uri="https://example.invalid/image.bin";
  return p;
}
}
int main() {
  Projects projects; Registry registry(projects); Source source; Verifier verifier; Images images;
  RepositoryProjectInstaller installer(source,verifier,projects,registry,images);
  auto invalid = pkg("0.9"); invalid.image_sha256 = "not-a-sha256";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  auto missing_board = pkg("0.9");
  missing_board.compatible_board_mask = 0;
  assert(installer.install(missing_board).code==OperationCode::InvalidPackage);
  assert(images.ids.empty());
  assert(installer.install(pkg("1.0")).ok());
  assert(projects.items.size()==1 && projects.items[0].identity.version=="1.0");
  assert(projects.items[0].compatible_board_mask==0x01U);
  assert(projects.items[0].image_verified);
  assert(installer.update(pkg("1.0")).ok());
  assert(images.ids.size()==1);
  auto same_version_changed_image = pkg("1.0");
  same_version_changed_image.image_sha256 = std::string(64, 'b');
  assert(installer.update(same_version_changed_image).code==OperationCode::InvalidPackage);
  assert(images.ids.size()==1 && projects.items[0].image_sha256==std::string(64, 'a'));
  assert(installer.install(pkg("1.0")).code==OperationCode::AlreadyExists);
  assert(installer.update(pkg("2.0")).ok());
  assert(projects.items.size()==1 && projects.items[0].identity.version=="2.0");
  assert(images.ids.size()==1);
  StorageSnapshot snapshot; assert(installer.snapshot(snapshot) && snapshot.total_bytes==4096);
  assert(installer.uninstall("radio").ok() && projects.items.empty());
  assert(images.ids.empty());
  assert(installer.uninstall("radio").code==OperationCode::NotFound);

  // A committed registry change must not hide a failed extent cleanup.
  assert(installer.install(pkg("3.0")).ok());
  images.fail_release = true;
  assert(installer.uninstall("radio").code==OperationCode::StorageUnavailable);
  assert(projects.items.empty());
  assert(!images.ids.empty());
  images.fail_release = false;
  assert(installer.install(pkg("4.0")).ok());
  images.fail_release = true;
  assert(installer.update(pkg("5.0")).code==OperationCode::StorageUnavailable);
  assert(projects.items.size()==1 && projects.items[0].identity.version=="5.0");
  images.fail_release = false;
  std::cout << "BOOT HUB repository installer tests passed\n";
}
