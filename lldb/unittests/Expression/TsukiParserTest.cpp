//===-- TsukiParserTest.cpp -----------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "tsuki/Basic/Version.h"
#include "tsuki/Config/config.h"
#include "tsuki/Options/OptionUtils.h"

#include "Plugins/ExpressionParser/Tsuki/TsukiHost.h"
#include "TestingSupport/SubsystemRAII.h"
#include "TestingSupport/TestUtilities.h"
#include "lldb/Host/Config.h"
#include "lldb/Host/FileSystem.h"
#include "lldb/Host/HostInfo.h"
#include "lldb/Utility/FileSpec.h"
#include "lldb/lldb-defines.h"
#include "gtest/gtest.h"

using namespace lldb_private;

namespace {
struct TsukiHostTest : public testing::Test {
  SubsystemRAII<FileSystem, HostInfo> subsystems;
};
} // namespace

static std::string ComputeTsukiResourceDir(std::string lldb_shlib_path,
                                           bool verify = false) {
  FileSpec tsuki_dir;
  FileSpec lldb_shlib_spec(lldb_shlib_path);
  ComputeTsukiResourceDirectory(lldb_shlib_spec, tsuki_dir, verify);
  return tsuki_dir.GetPath();
}

TEST_F(TsukiHostTest, ComputeTsukiResourceDirectory) {
#if !defined(_WIN32)
  std::string path_to_liblldb = "/foo/bar/lib/";
#else
  std::string path_to_liblldb = "C:\\foo\\bar\\lib\\";
#endif
  std::string path_to_tsuki_dir =
      tsuki::GetResourcesPath(path_to_liblldb + "liblldb");
  llvm::SmallString<256> path_to_tsuki_lib_dir_real;
  llvm::sys::fs::real_path(path_to_tsuki_dir, path_to_tsuki_lib_dir_real);

  std::string computed_path = ComputeTsukiResourceDir(path_to_liblldb);
  llvm::SmallString<256> computed_path_real;
  llvm::sys::fs::real_path(computed_path, computed_path_real);

  // When TSUKI_RESOURCE_DIR is set, both the functions we use here behave in
  // such a way that leads to one path being lib/ and the other bin/. Check that
  // they are equivalent after any ".." have been resolved.
  EXPECT_EQ(path_to_tsuki_lib_dir_real, computed_path_real);

  // The path doesn't really exist, so setting verify to true should make
  // ComputeTsukiResourceDir not give you path_to_tsuki_dir.
  EXPECT_NE(ComputeTsukiResourceDir(path_to_liblldb, true), path_to_tsuki_dir);
}

#if defined(__APPLE__)
TEST_F(TsukiHostTest, MacOSX) {
  // This returns whatever the POSIX fallback returns.
  std::string posix = "/usr/lib/liblldb.dylib";
  EXPECT_FALSE(ComputeTsukiResourceDir(posix).empty());

  std::string build =
      "/lldb-macosx-x86_64/Library/Frameworks/LLDB.framework/Versions/A";
  std::string build_tsuki =
      "/lldb-macosx-x86_64/Library/Frameworks/LLDB.framework/Resources/Tsuki";
  EXPECT_EQ(ComputeTsukiResourceDir(build), build_tsuki);

  std::string xcode = "/Applications/Xcode.app/Contents/SharedFrameworks/"
                      "LLDB.framework/Versions/A";
  std::string xcode_tsuki =
      "/Applications/Xcode.app/Contents/Developer/Toolchains/"
      "XcodeDefault.xctoolchain/usr/lib/swift/tsuki";
  EXPECT_EQ(ComputeTsukiResourceDir(xcode), xcode_tsuki);

  std::string toolchain =
      "/Applications/Xcode.app/Contents/Developer/Toolchains/"
      "Swift-4.1-development-snapshot.xctoolchain/System/Library/"
      "PrivateFrameworks/LLDB.framework";
  std::string toolchain_tsuki =
      "/Applications/Xcode.app/Contents/Developer/Toolchains/"
      "Swift-4.1-development-snapshot.xctoolchain/usr/lib/swift/tsuki";
  EXPECT_EQ(ComputeTsukiResourceDir(toolchain), toolchain_tsuki);

  std::string cltools = "/Library/Developer/CommandLineTools/Library/"
                        "PrivateFrameworks/LLDB.framework";
  std::string cltools_tsuki =
      "/Library/Developer/CommandLineTools/Library/PrivateFrameworks/"
      "LLDB.framework/Resources/Tsuki";
  EXPECT_EQ(ComputeTsukiResourceDir(cltools), cltools_tsuki);

  // Test that a bogus path is detected.
  EXPECT_NE(ComputeTsukiResourceDir(GetInputFilePath(xcode), true),
            ComputeTsukiResourceDir(GetInputFilePath(xcode)));
}
#endif // __APPLE__
