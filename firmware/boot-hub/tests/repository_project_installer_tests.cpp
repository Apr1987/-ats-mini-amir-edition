#include "repository_project_installer.hpp"

#include <algorithm>
#include <cassert>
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
    if (uncertain_add) return result(OperationCode::CommitUncertain, "commit outcome unknown");
    if (fail_add) return result(OperationCode::StorageUnavailable, "add failed");
    projects.items.push_back(p); return result(OperationCode::Ok, "added");
  }
  OperationResult replace(const InstalledProject& p) override {
    ++replace_calls;
    if (uncertain_replace) return result(OperationCode::CommitUncertain, "commit outcome unknown");
    if (fail_replace) return result(OperationCode::StorageUnavailable, "replace failed");
    for (auto& old : projects.items)
      if (old.identity.id == p.identity.id) {
        old = p; return result(OperationCode::Ok, "replaced");
      }
    return result(OperationCode::NotFound, "missing");
  }
  OperationResult remove(std::string_view id) override {
    ++remove_calls;
    if (uncertain_remove) return result(OperationCode::CommitUncertain, "commit outcome unknown");
    if (fail_remove) return result(OperationCode::StorageUnavailable, "remove failed");
    for (auto it = projects.items.begin(); it != projects.items.end(); ++it)
      if (it->identity.id == id) {
        projects.items.erase(it); return result(OperationCode::Ok, "removed");
      }
    return result(OperationCode::NotFound, "missing");
  }
  Projects& projects;
  bool fail_add=false, fail_replace=false, fail_remove=false;
  bool uncertain_add=false, uncertain_replace=false, uncertain_remove=false;
  unsigned add_calls=0, replace_calls=0, remove_calls=0;
};

class Source final : public IPackageSource {
 public:
  OperationResult fetch(std::string_view, std::vector<std::uint8_t>& out) override {
    ++calls;
    if (fail) return result(OperationCode::NetworkUnavailable, "offline");
    out = bytes; return result(OperationCode::Ok, "downloaded");
  }
  std::vector<std::uint8_t> bytes{1,2,3,4};
  bool fail=false;
  unsigned calls=0;
};

class Verifier final : public IImageVerifier {
 public:
  OperationResult verify(const PackageManifest&, const std::vector<std::uint8_t>&) override {
    ++calls;
    return fail ? result(OperationCode::VerificationFailed, "signature rejected")
                : result(OperationCode::Ok, "verified");
  }
  bool fail=false;
  unsigned calls=0;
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
  OperationResult write(std::uint32_t, const std::vector<std::uint8_t>& image) override {
    ++write_calls;
    if (fail_write) return result(OperationCode::StorageUnavailable, "write failed");
    stored_image = image;
    return result(OperationCode::Ok, "written");
  }
  bool supportsReadbackVerification() const noexcept override { return readback_enabled; }
  OperationResult readChunk(std::uint32_t, std::uint32_t offset,
                            std::uint8_t* bytes, std::size_t size) override {
    if (fail_readback || bytes == nullptr || offset > stored_image.size() ||
        size > stored_image.size() - offset)
      return result(OperationCode::VerificationFailed, "read-back failed");
    std::copy_n(stored_image.begin() + offset, size, bytes);
    return result(OperationCode::Ok, "read-back");
  }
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
  bool short_extent=false, fail_snapshot=false, readback_enabled=false, fail_readback=false;
  std::vector<std::uint8_t> stored_image;
  unsigned reserve_calls=0, write_calls=0, release_calls=0;
  std::map<std::string,std::uint32_t> ids;
};


class LegacyReadbackVerifier final : public IImageVerifier {
 public:
  OperationResult verify(const PackageManifest&, const std::vector<std::uint8_t>&) override {
    return result(OperationCode::Ok, "legacy image verified");
  }
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult begin(const PackageManifest&) override {
    ++begins; active=true; return result(OperationCode::Ok, "read-back digest begun");
  }
  OperationResult update(const std::uint8_t*, std::size_t) override {
    return result(OperationCode::Ok, "read-back digest updated");
  }
  OperationResult finish() override {
    active=false; return result(OperationCode::Ok, "read-back digest finished");
  }
  void abort() noexcept override { ++aborts; active=false; }
  bool active=false;
  unsigned begins=0, aborts=0;
};

class StreamingSource final : public IPackageSource {
 public:
  OperationResult fetch(std::string_view, std::vector<std::uint8_t>&) override {
    return result(OperationCode::Unsupported, "legacy path should not run");
  }
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult fetchChunks(std::string_view, IPackageChunkSink& sink) override {
    ++calls;
    const std::uint8_t first[]{1,2};
    auto r=sink.consume(first, sizeof(first));
    if (!r.ok())
      return ignore_sink_error ? result(OperationCode::Ok, "transport completed") : r;
    if (fail_after_first_chunk)
      return result(OperationCode::NetworkUnavailable, "stream interrupted");
    if (overrun) {
      const std::uint8_t second[]{3,4,5};
      const auto rejected=sink.consume(second, sizeof(second));
      // Some transports may report a clean HTTP transfer even when the
      // consumer rejected an overlong body. The installer must preserve the
      // sink's failure independently of the transport result.
      return ignore_sink_error ? result(OperationCode::Ok, "transport completed") : rejected;
    }
    const std::uint8_t second[]{3,4};
    return sink.consume(second, sizeof(second));
  }
  bool fail_after_first_chunk=false;
  bool overrun=false;
  bool ignore_sink_error=false;
  unsigned calls=0;
};

class StreamingVerifier final : public IImageVerifier {
 public:
  OperationResult verify(const PackageManifest&, const std::vector<std::uint8_t>&) override {
    return result(OperationCode::Unsupported, "legacy path should not run");
  }
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult begin(const PackageManifest&) override { ++begins; active=true; return result(OperationCode::Ok,"begun"); }
  OperationResult update(const std::uint8_t*, std::size_t) override { return result(OperationCode::Ok,"updated"); }
  OperationResult finish() override {
    ++finishes;
    if (fail_finish || (fail_readback && (begins % 2U) == 1U))
      return result(OperationCode::VerificationFailed,"digest mismatch");
    active=false; return result(OperationCode::Ok,"finished");
  }
  void abort() noexcept override { ++aborts; active=false; }
  bool active=false, fail_finish=false, fail_readback=false;
  unsigned begins=0, finishes=0, aborts=0;
};

class StreamingImages final : public IProjectImageStore {
 public:
  OperationResult reserve(std::string_view, std::uint32_t size,
      std::uint32_t& offset, std::uint32_t& length) override {
    reserved=true; offset=0; length=size; return result(OperationCode::Ok,"reserved");
  }
  OperationResult write(std::uint32_t, const std::vector<std::uint8_t>&) override {
    return result(OperationCode::Unsupported,"legacy path should not run");
  }
  bool supportsStreaming() const noexcept override { return true; }
  OperationResult beginWrite(std::uint32_t, std::uint32_t) override {
    ++begins;
    if (fail_begin) return result(OperationCode::StorageUnavailable,"begin failed");
    active=true; return result(OperationCode::Ok,"begun");
  }
  OperationResult writeChunk(std::uint32_t, const std::uint8_t* bytes, std::size_t size) override {
    if (fail_chunk) return result(OperationCode::StorageUnavailable,"chunk write failed");
    image.insert(image.end(), bytes, bytes + size);
    return result(OperationCode::Ok,"written");
  }
  OperationResult finishWrite() override {
    ++finishes;
    if (fail_finish) return result(OperationCode::VerificationFailed,"read-back mismatch");
    active=false; return result(OperationCode::Ok,"finished");
  }
  void abortWrite() noexcept override { ++aborts; active=false; image.clear(); }
  bool supportsReadbackVerification() const noexcept override { return true; }
  OperationResult readChunk(std::uint32_t, std::uint32_t image_offset,
                            std::uint8_t* bytes, std::size_t size) override {
    if (image_offset > image.size() || size > image.size() - image_offset)
      return result(OperationCode::VerificationFailed,"read-back range invalid");
    std::copy_n(image.begin() + image_offset, size, bytes);
    return result(OperationCode::Ok,"read-back loaded");
  }
  OperationResult release(std::string_view) override { reserved=false; image.clear(); return result(OperationCode::Ok,"released"); }
  bool snapshot(StorageSnapshot& out) const override { out={}; return true; }
  bool fail_begin=false, fail_chunk=false, fail_finish=false;
  bool active=false, reserved=false;
  std::vector<std::uint8_t> image;
  unsigned begins=0, finishes=0, aborts=0;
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
  invalid=pkg("0.9"); invalid.identity.id=std::string(32,'x');
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.version=std::string(32,'v');
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.id="Bad-ID";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.id="bad-";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.id="bad id";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.identity.id=std::string("ra\0dio",6);
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.image_size=5U;
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.compatible_board_mask=0;
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.image_size=CatalogRepository::kMaxImageBytes+1U;
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.package_uri="http://example.invalid/image.bin";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  invalid=pkg("0.9"); invalid.package_uri="file:///tmp/image.bin";
  assert(installer.install(invalid).code==OperationCode::InvalidPackage);
  assert(source.calls==0 && verifier.calls==0 && images.reserve_calls==0);

  source.fail=true;
  const auto network_failure=installer.install(pkg("0.9"));
  if (network_failure.code!=OperationCode::NetworkUnavailable) {
    std::cerr << "unexpected network failure result: "
              << static_cast<int>(network_failure.code) << " / "
              << network_failure.message << "\\n";
  }
  assert(network_failure.code==OperationCode::NetworkUnavailable);
  assert(verifier.calls==0 && images.reserve_calls==1 && images.ids.empty());
  source.fail=false;
  source.bytes={1,2};
  assert(installer.install(pkg("0.9")).code==OperationCode::InvalidPackage);
  assert(images.reserve_calls==2 && images.ids.empty());
  source.bytes={1,2,3,4};

  verifier.fail=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::VerificationFailed);
  assert(images.reserve_calls==3 && images.ids.empty());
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

  registry.uncertain_add=true;
  assert(installer.install(pkg("0.9")).code==OperationCode::CommitUncertain);
  assert(projects.items.empty() && images.ids.size()==1);
  registry.uncertain_add=false;
  images.ids.clear();

  assert(installer.install(pkg("1.0")).ok());
  assert(projects.items.size()==1 && projects.items[0].identity.version=="1.0");
  assert(projects.items[0].compatible_board_mask==0x01U && projects.items[0].image_verified);
  assert(images.ids.size()==1);
  assert(installer.install(pkg("1.0")).code==OperationCode::AlreadyExists);

  registry.uncertain_replace=true;
  assert(installer.update(pkg("1.1")).code==OperationCode::CommitUncertain);
  assert(projects.items[0].identity.version=="1.0" && images.ids.size()==2);
  registry.uncertain_replace=false;
  images.ids.erase("radio:1.1:"+std::string(64,'a'));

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

  registry.uncertain_remove=true;
  assert(installer.uninstall("radio").code==OperationCode::CommitUncertain);
  assert(projects.items.size()==1 && images.ids.size()==1);
  registry.uncertain_remove=false;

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


  // A legacy non-streaming downloader can still use the streaming verifier
  // for flash read-back. If flash read-back fails before verifier.finish(),
  // the verifier context must be aborted so the next operation is not stuck Busy.
  Source legacy_readback_source;
  LegacyReadbackVerifier legacy_readback_verifier;
  Images legacy_readback_images;
  legacy_readback_images.readback_enabled=true;
  legacy_readback_images.fail_readback=true;
  Projects legacy_readback_projects;
  Registry legacy_readback_registry(legacy_readback_projects);
  RepositoryProjectInstaller legacy_readback_installer(
      legacy_readback_source, legacy_readback_verifier, legacy_readback_projects,
      legacy_readback_registry, legacy_readback_images);
  const auto legacy_readback_failure =
      legacy_readback_installer.install(pkg("2.5"));
  assert(legacy_readback_failure.code==OperationCode::VerificationFailed);
  assert(legacy_readback_verifier.begins==1);
  assert(legacy_readback_verifier.aborts==1 && !legacy_readback_verifier.active);
  assert(legacy_readback_images.ids.empty() && legacy_readback_projects.items.empty());

  // Streaming failures must abort both stateful adapters, including a failure
  // between verifier.begin() and image-store beginWrite().
  StreamingSource stream_source; StreamingVerifier stream_verifier;
  StreamingImages stream_images; Projects stream_projects; Registry stream_registry(stream_projects);
  RepositoryProjectInstaller stream_installer(stream_source,stream_verifier,stream_projects,stream_registry,stream_images);
  stream_images.fail_begin=true;
  assert(stream_installer.install(pkg("3.0")).code==OperationCode::StorageUnavailable);
  assert(stream_verifier.begins==1 && stream_verifier.aborts==1 && !stream_verifier.active);
  assert(stream_images.aborts==1 && !stream_images.active && !stream_images.reserved);
  stream_images.fail_begin=false; stream_source.fail_after_first_chunk=true;
  assert(stream_installer.install(pkg("3.1")).code==OperationCode::NetworkUnavailable);
  assert(stream_verifier.aborts==2 && !stream_verifier.active);
  assert(stream_images.aborts==2 && !stream_images.active && !stream_images.reserved);

  stream_source.fail_after_first_chunk=false;
  // Successful bounded streaming publishes only after both adapters finish.
  assert(stream_installer.install(pkg("3.2")).ok());
  assert(stream_verifier.finishes==2 && stream_images.finishes==1);
  assert(stream_projects.items.size()==1 && stream_projects.items[0].image_verified);

  // A digest-finalization failure must abort the image writer and never
  // publish a registry entry.
  assert(stream_installer.uninstall("radio").ok());
  stream_verifier.fail_finish=true;
  const auto digest_finish_failure=stream_installer.install(pkg("3.25"));
  assert(digest_finish_failure.code==OperationCode::VerificationFailed);
  assert(stream_verifier.aborts==3 && !stream_verifier.active);
  assert(stream_images.aborts==3 && !stream_images.active && !stream_images.reserved);
  assert(stream_projects.items.empty());
  stream_verifier.fail_finish=false;

  // A digest mismatch found only when hashing bytes read back from flash must
  // reject the image before its registry entry is published.
  stream_verifier.fail_readback=true;
  const auto readback_digest_failure=stream_installer.install(pkg("3.255"));
  assert(readback_digest_failure.code==OperationCode::VerificationFailed);
  assert(stream_verifier.aborts==4 && !stream_verifier.active);
  assert(stream_images.aborts==4 && !stream_images.active && !stream_images.reserved);
  assert(stream_projects.items.empty());
  stream_verifier.fail_readback=false;

  // A flash read-back/finalization failure has the same fail-closed outcome.
  stream_images.fail_finish=true;
  const auto image_finish_failure=stream_installer.install(pkg("3.26"));
  assert(image_finish_failure.code==OperationCode::VerificationFailed);
  assert(stream_verifier.aborts==5 && !stream_verifier.active);
  assert(stream_images.aborts==5 && !stream_images.active && !stream_images.reserved);
  assert(stream_projects.items.empty());
  stream_images.fail_finish=false;

  // A chunk write failure stops the stream immediately and releases its
  // uncommitted reservation without publishing a partial project.
  stream_images.fail_chunk=true;
  const auto chunk_write_failure=stream_installer.install(pkg("3.27"));
  assert(chunk_write_failure.code==OperationCode::StorageUnavailable);
  assert(stream_verifier.aborts==6 && !stream_verifier.active);
  assert(stream_images.aborts==6 && !stream_images.active && !stream_images.reserved);
  assert(stream_projects.items.empty());
  stream_images.fail_chunk=false;

  // A transport that suppresses a flash-sink error must not turn a failed
  // image write into a successful installation.
  stream_images.fail_chunk=true;
  stream_source.ignore_sink_error=true;
  const auto ignored_chunk_failure=stream_installer.install(pkg("3.28"));
  assert(ignored_chunk_failure.code==OperationCode::StorageUnavailable);
  assert(stream_verifier.aborts==7 && !stream_verifier.active);
  assert(stream_images.aborts==7 && !stream_images.active && !stream_images.reserved);
  assert(stream_projects.items.empty());
  stream_images.fail_chunk=false;
  stream_source.ignore_sink_error=false;

  assert(stream_installer.uninstall("radio").code==OperationCode::NotFound);

  // A transport exceeding the manifest length is rejected before extra bytes
  // reach flash, and both stateful adapters are aborted.
  stream_source.overrun=true;
  stream_source.ignore_sink_error=true;
  assert(stream_installer.install(pkg("3.3")).code==OperationCode::InvalidPackage);
  assert(stream_verifier.aborts==8 && !stream_verifier.active);
  assert(stream_images.aborts==8 && !stream_images.active && !stream_images.reserved);

  // Trusted backup recovery reinstalls a newer catalog-matched release
  // through the normal verifier and registry publication point. Restoring the
  // exact already-installed release is rejected before reserving its extent.
  Projects restore_projects;
  Registry restore_registry(restore_projects);
  Source restore_source;
  Verifier restore_verifier;
  Images restore_images;
  RepositoryProjectInstaller restore_installer(
      restore_source, restore_verifier, restore_projects,
      restore_registry, restore_images);
  assert(restore_installer.install(pkg("1.0")).ok());
  const unsigned restore_fetches_before = restore_source.calls;
  assert(restore_installer.restore(pkg("1.0")).code == OperationCode::AlreadyExists);
  assert(restore_installer.restore(pkg("1.0", 'b')).code == OperationCode::InvalidPackage);
  assert(restore_source.calls == restore_fetches_before);
  assert(restore_installer.restore(pkg("1.1")).ok());
  assert(restore_projects.items.size() == 1U);
  assert(restore_projects.items[0].identity.version == "1.1");
  assert(restore_images.ids.size() == 1U);
  assert(restore_images.ids.find("radio:1.0:" + std::string(64, 'a')) ==
         restore_images.ids.end());
  assert(restore_images.ids.find("radio:1.1:" + std::string(64, 'a')) !=
         restore_images.ids.end());

  std::cout << "BOOT HUB repository installer failure-matrix tests passed\n";
}
