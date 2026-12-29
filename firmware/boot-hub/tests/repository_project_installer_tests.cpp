#include "repository_project_installer.hpp"

#include <cassert>
#include <algorithm>
#include <iostream>
#include <map>
#include <string>

using namespace amir::boot_hub;

namespace {
OperationResult result(OperationCode code, const char* message) {
  return {code, message};
}

class Projects final : public IProjectRepository {
 public:
  bool list(std::vector<InstalledProject>& out) const override {
    out = items; return list_ok;
  }
  bool find(std::string_view id, InstalledProject& out) const override {
    for (const auto& p : items)
      if (p.identity.id == id) { out = p; return true; }
    return false;
  }
  std::vector<InstalledProject> items;
  bool list_ok = true;
};

class Registry final : public IProjectRegistryWriter {
 public:
  explicit Registry(Projects& p) : projects(p) {}
  OperationResult add(const InstalledProject& p) override {
    ++add_calls;
    if (fail_add) return result(OperationCode::StorageUnavailable, "add failed");
    projects.items.push_back(p); return result(OperationCode::Ok, "added");
  }
  OperationResult replace(const InstalledProject& p) override {
    ++replace_calls;
    if (fail_replace) return result(OperationCode::StorageUnavailable, "replace failed");
    for (auto& old : projects.items)
      if (old.identity.id == p.identity.id) {
        old = p; return result(OperationCode::Ok, "replaced");
      }
    return result(OperationCode::NotFound, "missing");
  }
  OperationResult remove(std::string_view id) override {
    ++remove_calls;
    if (fail_remove) return result(OperationCode::StorageUnavailable, "remove failed");
    for (auto it = projects.items.begin(); it != projects.items.end(); ++it)
      if (it->identity.id == id) {
        projects.items.erase(it); return result(OperationCode::Ok, "removed");
      }
    return result(OperationCode::NotFound, "missing");
  }
  Projects& projects;
  bool fail_add=false, fail_replace=false, fail_remove=false;
  unsigned add_calls=0, replace_calls=0, remove_calls=0;
};

class Source final : public IPackageSource {
 public:
  OperationResult fetch(std::string_view, std::vector<std::uint8_t>& out) override {
    ++calls;
    if (fail) return result(OperationCode::NetworkUnavailable, "offline");
    out = bytes; return result(OperationCode::Ok, "downloaded");
  }
  bool supportsStreaming() const noexcept override { return streaming; }
  OperationResult fetchChunks(std::string_view, IPackageChunkSink& sink) override {
    ++stream_calls;
    for (std::size_t offset=0; offset<bytes.size(); offset+=2U) {
      const auto count=std::min<std::size_t>(2U,bytes.size()-offset);
      auto r=sink.consume(bytes.data()+offset,count);
      if(!r.ok()) return r;
    }
    return result(OperationCode::Ok,"streamed");
  }
  std::vector<std::uint8_t> bytes{1,2,3,4};
  bool fail=false, streaming=false;
  unsigned calls=0, stream_calls=0;
};

class Verifier final : public IImageVerifier {
 public:
  OperationResult verify(const PackageManifest&, const std::vector<std::uint8_t>&) override {
    ++calls;
    return fail ? result(OperationCode::VerificationFailed, "signature rejected")
                : result(OperationCode::Ok, "verified");
  }
  bool supportsStreaming() const noexcept override { return streaming; }
  OperationResult begin(const PackageManifest&) override {
    ++stream_begins; return result(OperationCode::Ok,"begin");
  }
  OperationResult update(const std::uint8_t*, std::size_t size) override {
    stream_bytes+=static_cast<unsigned>(size); return result(OperationCode::Ok,"update");
  }
  OperationResult finish() override {
    ++stream_finishes; return result(OperationCode::Ok,"finish");
  }
  void abort() noexcept override { ++stream_aborts; }
  bool fail=false, streaming=false;
  unsigned calls=0, stream_begins=0, stream_finishes=0, stream_aborts=0, stream_bytes=0;
};

class Images final : public IProjectImageStore {
 public:
  OperationResult reserve(std::string_view id, std::uint32_t size,
                          std::uint32_t& offset, std::uint32_t& length) override {
    ++reserve_calls;
    if (fail_reserve) return result(OperationCode::InsufficientSpace, "full");
    offset=next; length=short_extent ? size-1U : size; next+=size;
    ids[std::string(id)]=offset;
    return result(OperationCode::Ok, "reserved");
  }
  OperationResult write(std::uint32_t, const std::vector<std::uint8_t>&) override {
    ++write_calls;
    return fail_write ? result(OperationCode::StorageUnavailable, "write failed")
                      : result(OperationCode::Ok, "written");
  }
  bool supportsStreaming() const noexcept override { return streaming; }
  OperationResult beginWrite(std::uint32_t, std::uint32_t) override {
    ++stream_begins; stream_active=true;
    return result(OperationCode::Ok,"stream begin");
  }
  OperationResult writeChunk(std::uint32_t, const std::uint8_t*, std::size_t size) override {
    if(!stream_active) return result(OperationCode::StorageUnavailable,"no stream");
    stream_bytes+=static_cast<unsigned>(size);
    return result(OperationCode::Ok,"chunk");
  }
  OperationResult finishWrite() override {
    ++stream_finishes; stream_active=false;
    return result(OperationCode::Ok,"stream finish");
  }
  void abortWrite() noexcept override { ++stream_aborts; stream_active=false; }
  OperationResult release(std::string_view id) override {
    ++release_calls;
    if (fail_release) return result(OperationCode::StorageUnavailable, "release failed");
    ids.erase(std::string(id)); return result(OperationCode::Ok, "released");
  }
  bool snapshot(StorageSnapshot& out) const override {
    if (fail_snapshot) return false;
    out.total_bytes=4096; out.free_bytes=2048; return true;
  }
  std::uint32_t next=0;
  bool fail_reserve=false, fail_write=false, fail_release=false;
  bool short_extent=false, fail_snapshot=false, streaming=false, stream_active=false;
  unsigned reserve_calls=0, write_calls=0, release_calls=0;
  unsigned stream_begins=0, stream_finishes=0, stream_aborts=0, stream_bytes=0;
  std::map<std::string,std::uint32_t> ids;
};

PackageManifest pkg(std::string version, char digest='a') {
  PackageManifest p;
  p.identity.id="radio"; p.identity.name="Radio";
  p.identity.version=std::move(version); p.image_size=4;
  p.compatible_board_mask=0x01U;
  p.image_sha256=std::string(64, digest);
  p.package_uri="https://example.invalid/image.bin";
  return p;
}
}

int main() {
  Projects projects; Registry registry(projects); Source source;
  Verifier verifier; Images images;
  RepositoryProjectInstaller installer(source,verifier,projects,registry,images);

  // Manifest validation happens before network, verifier, or flash allocation.
  auto invalid=pkg("0.9"); invalid.image_sha256="not-a-sha256";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.name.clear();
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.id=std::string(48,'x');
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.version=std::string(32,'v');
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.id=std::string("ra\0dio",6);
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.compatible_board_mask=0;
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  assert(source.calls==0 && verifier.calls==0 && images.reserve_calls==0);

  source.fail=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::NetworkUnavailable);
  assert(verifier.calls==0 && images.reserve_calls==0);
  source.fail=false;
  source.bytes={1,2};
  assert(installer.install(pkg("0.9")).code==OperationCode::InvalidPackage);
  assert(images.reserve_calls==0);
  source.bytes={1,2,3,4};

  verifier.fail=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::VerificationFailed);
  assert(images.reserve_calls==0);
  verifier.fail=false;

  images.fail_reserve=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::InsufficientSpace);
  assert(images.write_calls==0);
  images.fail_reserve=false;

  images.short_extent=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::StorageUnavailable);
  assert(images.ids.empty());
  images.short_extent=false;

  images.fail_write=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::StorageUnavailable);
  assert(images.ids.empty());
  images.fail_write=false;

  // If cleanup itself fails, report storage failure instead of hiding the leak.
  images.fail_write=true; images.fail_release=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::StorageUnavailable);
  assert(!images.ids.empty());
  images.fail_write=false; images.fail_release=false; images.ids.clear();

  registry.fail_add=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::StorageUnavailable);
  assert(projects.items.empty() && images.ids.empty());
  registry.fail_add=false;

  registry.fail_add=true; images.fail_release=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::StorageUnavailable);
  assert(projects.items.empty() && !images.ids.empty());
  registry.fail_add=false; images.fail_release=false; images.ids.clear();

  assert(installer.install(pkg("1.0")).ok());
  assert(projects.items.size()==1 && projects.items[0].identity.version=="1.0");
  assert(projects.items[0].compatible_board_mask==0x01U && projects.items[0].image_verified);
  assert(images.ids.size()==1);
  assert(installer.install(pkg("1.0")).code==OperationCode::AlreadyExists);

  // Idempotent update and same-version digest mutation are distinct cases.
  assert(installer.update(pkg("1.0")).ok());
  auto changed_digest=pkg("1.0",'b');
  assert(installer.update(changed_digest).code==OperationCode::InvalidPackage);
  assert(images.ids.size()==1 && projects.items[0].image_sha256==std::string(64,'a'));

  // Failed registry replacement must retain old release and retire staged bytes.
  registry.fail_replace=true;
  assert(installer.update(pkg("2.0")).code==OperationCode::StorageUnavailable);
  assert(projects.items[0].identity.version=="1.0" && images.ids.size()==1);
  registry.fail_replace=false;

  // Failed cleanup after commit is reported, but the new release remains active.
  images.fail_release=true;
  assert(installer.update(pkg("2.0")).code==OperationCode::StorageUnavailable);
  assert(projects.items[0].identity.version=="2.0" && images.ids.size()==2);
  images.fail_release=false;
  // Remove the intentionally orphaned old allocation from this mock fixture.
  images.ids.erase("radio:1.0:"+std::string(64,'a'));

  StorageSnapshot snapshot;
  assert(installer.snapshot(snapshot) && snapshot.total_bytes==4096);
  images.fail_snapshot=true;
  assert(!installer.snapshot(snapshot));
  images.fail_snapshot=false;

  registry.fail_remove=true;
  assert(installer.uninstall("radio").code==OperationCode::StorageUnavailable);
  assert(projects.items.size()==1 && images.ids.size()==1);
  registry.fail_remove=false;

  images.fail_release=true;
  assert(installer.uninstall("radio").code==OperationCode::StorageUnavailable);
  assert(projects.items.empty() && !images.ids.empty());
  images.fail_release=false;
  images.ids.clear();
  assert(installer.uninstall("radio").code==OperationCode::NotFound);

  // Streaming stages bounded chunks directly into storage and hashes incrementally.
  Projects stream_projects; Registry stream_registry(stream_projects);
  Source stream_source; stream_source.streaming=true;
  Verifier stream_verifier; stream_verifier.streaming=true;
  Images stream_images; stream_images.streaming=true;
  RepositoryProjectInstaller stream_installer(
      stream_source,stream_verifier,stream_projects,stream_registry,stream_images);
  assert(stream_installer.install(pkg("3.0")).ok());
  assert(stream_source.calls==0 && stream_source.stream_calls==1);
  assert(stream_verifier.stream_begins==1 && stream_verifier.stream_finishes==1);
  assert(stream_verifier.stream_bytes==4 && stream_verifier.stream_aborts==0);
  assert(stream_images.write_calls==0 && stream_images.stream_begins==1);
  assert(stream_images.stream_bytes==4 && stream_images.stream_finishes==1);
  assert(stream_images.stream_aborts==0 && stream_projects.items.size()==1);

  std::cout << "BOOT HUB repository installer failure-matrix and streaming tests passed\n";
}
