//===-- TsukiHost.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TsukiHost.h"

#include "tsuki/Basic/Version.h"
#include "tsuki/Config/config.h"
#include "tsuki/Options/OptionUtils.h"

#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Threading.h"

#include "lldb/Host/Config.h"
#include "lldb/Host/FileSystem.h"
#include "lldb/Host/HostInfo.h"
#include "lldb/Utility/FileSpec.h"
#include "lldb/Utility/LLDBLog.h"
#include "lldb/Utility/Log.h"

#include <string>

using namespace lldb_private;

static bool VerifyTsukiPath(const llvm::Twine &tsuki_path) {
  if (FileSystem::Instance().IsDirectory(tsuki_path))
    return true;
  Log *log = GetLog(LLDBLog::Host);
  LLDB_LOGF(log,
            "VerifyTsukiPath(): "
            "failed to stat tsuki resource directory at \"%s\"",
            tsuki_path.str().c_str());
  return false;
}

///
/// This will compute the tsuki resource directory assuming that tsuki was
/// installed with the same prefix as lldb.
///
/// If verify is true, the first candidate resource directory will be returned.
/// This mode is only used for testing.
///
static bool DefaultComputeTsukiResourceDirectory(FileSpec &lldb_shlib_spec,
                                                 FileSpec &file_spec,
                                                 bool verify) {
  Log *log = GetLog(LLDBLog::Host);
  std::string raw_path = lldb_shlib_spec.GetPath();
  llvm::StringRef parent_dir = llvm::sys::path::parent_path(raw_path);
  static const std::string tsuki_resource_path =
      tsuki::GetResourcesPath("bin/lldb");

  static const llvm::StringRef kResourceDirSuffixes[] = {
      // LLVM.org's build of LLDB uses the tsuki resource directory placed
      // in $install_dir/lib{,64}/tsuki/$tsuki_version or
      // $install_dir/bin/$TSUKI_RESOURCE_DIR
      tsuki_resource_path,
      // swift-lldb uses the tsuki resource directory copied from swift, which
      // by default is placed in $install_dir/lib{,64}/lldb/tsuki. LLDB places
      // it there, so we use LLDB_INSTALL_LIBDIR_BASENAME.
      LLDB_INSTALL_LIBDIR_BASENAME "/lldb/tsuki",
  };

  for (const auto &Suffix : kResourceDirSuffixes) {
    llvm::SmallString<256> tsuki_dir(parent_dir);
    llvm::SmallString<32> relative_path(Suffix);
    llvm::sys::path::native(relative_path);
    llvm::sys::path::append(tsuki_dir, relative_path);
    if (!verify || VerifyTsukiPath(tsuki_dir)) {
      LLDB_LOG(log,
               "DefaultComputeTsukiResourceDir: Setting TsukiResourceDir "
               "to \"{0}\", verify = {1}",
               tsuki_dir.str(), verify ? "true" : "false");
      file_spec.SetDirectory(tsuki_dir);
      FileSystem::Instance().Resolve(file_spec);
      return true;
    }
  }

  return false;
}

bool lldb_private::ComputeTsukiResourceDirectory(FileSpec &lldb_shlib_spec,
                                                 FileSpec &file_spec,
                                                 bool verify) {
#if !defined(__APPLE__)
  return DefaultComputeTsukiResourceDirectory(lldb_shlib_spec, file_spec,
                                              verify);
#else
  std::string raw_path = lldb_shlib_spec.GetPath();

  auto rev_it = llvm::sys::path::rbegin(raw_path);
  auto r_end = llvm::sys::path::rend(raw_path);

  // Check for a Posix-style build of LLDB.
  while (rev_it != r_end) {
    if (*rev_it == "LLDB.framework")
      break;
    ++rev_it;
  }

  // We found a non-framework build of LLDB
  if (rev_it == r_end)
    return DefaultComputeTsukiResourceDirectory(lldb_shlib_spec, file_spec,
                                                verify);

  // Inside Xcode and in Xcode toolchains LLDB is always in lockstep
  // with the Swift compiler, so it can reuse its Tsuki resource
  // directory. This allows LLDB and the Swift compiler to share the
  // same Tsuki module cache.
  llvm::SmallString<256> tsuki_path;
  const char *swift_tsuki_resource_dir = "usr/lib/swift/tsuki";
  auto parent = std::next(rev_it);
  if (parent != r_end && *parent == "SharedFrameworks") {
    // This is the top-level LLDB in the Xcode.app bundle.
    // E.g., "Xcode.app/Contents/SharedFrameworks/LLDB.framework/Versions/A"
    raw_path.resize(parent - r_end);
    llvm::sys::path::append(tsuki_path, raw_path,
                            "Developer/Toolchains/XcodeDefault.xctoolchain",
                            swift_tsuki_resource_dir);
    if (!verify || VerifyTsukiPath(tsuki_path)) {
      file_spec.SetDirectory(tsuki_path);
      FileSystem::Instance().Resolve(file_spec);
      return true;
    }
  } else if (parent != r_end && *parent == "PrivateFrameworks" &&
             std::distance(parent, r_end) > 2) {
    ++parent;
    ++parent;
    if (*parent == "System") {
      // This is LLDB inside an Xcode toolchain.
      // E.g., "Xcode.app/Contents/Developer/Toolchains/"               \
      //       "My.xctoolchain/System/Library/PrivateFrameworks/LLDB.framework"
      raw_path.resize(parent - r_end);
      llvm::sys::path::append(tsuki_path, raw_path, swift_tsuki_resource_dir);
      if (!verify || VerifyTsukiPath(tsuki_path)) {
        file_spec.SetDirectory(tsuki_path);
        FileSystem::Instance().Resolve(file_spec);
        return true;
      }
    }
  }

  // Fall back to the Tsuki resource directory inside the framework.
  raw_path = lldb_shlib_spec.GetPath();
  raw_path.resize(rev_it - r_end);
  raw_path.append("LLDB.framework/Resources/Tsuki");
  file_spec.SetDirectory(raw_path);
  FileSystem::Instance().Resolve(file_spec);
  return true;
#endif // __APPLE__
}

FileSpec lldb_private::GetTsukiResourceDir() {
  static FileSpec g_cached_resource_dir;
  static llvm::once_flag g_once_flag;
  llvm::call_once(g_once_flag, []() {
    if (FileSpec lldb_file_spec = HostInfo::GetShlibDir())
      ComputeTsukiResourceDirectory(lldb_file_spec, g_cached_resource_dir,
                                    true);
    Log *log = GetLog(LLDBLog::Host);
    LLDB_LOGF(log, "GetTsukiResourceDir() => '%s'",
              g_cached_resource_dir.GetPath().c_str());
  });
  return g_cached_resource_dir;
}
