//===---- ObjCModuleTest.cpp - tsuki-tidy ---------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TsukiTidyOptions.h"
#include "tsuki/Basic/LLVM.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "gtest/gtest.h"

namespace tsuki {
namespace tidy {
namespace test {

TEST(TsukiTidyOptionsProvider, InMemoryFileSystems) {
  llvm::IntrusiveRefCntPtr<llvm::vfs::InMemoryFileSystem> FileSystem(
      new llvm::vfs::InMemoryFileSystem);

  StringRef BaseTsukiTidy = R"(
    Checks: -*,tsuki-diagnostic-*
  )";
  StringRef Sub1TsukiTidy = R"(
    Checks: readability-*
    InheritParentConfig: true
  )";
  StringRef Sub2TsukiTidy = R"(
    Checks: bugprone-*,misc-*,tsuki-diagnostic-*
    InheritParentConfig: false
    )";
  FileSystem->addFile("ProjectRoot/.tsuki-tidy", 0,
                      llvm::MemoryBuffer::getMemBuffer(BaseTsukiTidy));
  FileSystem->addFile("ProjectRoot/SubDir1/.tsuki-tidy", 0,
                      llvm::MemoryBuffer::getMemBuffer(Sub1TsukiTidy));
  FileSystem->addFile("ProjectRoot/SubDir1/File.cpp", 0,
                      llvm::MemoryBuffer::getMemBuffer(""));
  FileSystem->addFile("ProjectRoot/SubDir1/SubDir2/.tsuki-tidy", 0,
                      llvm::MemoryBuffer::getMemBuffer(Sub2TsukiTidy));
  FileSystem->addFile("ProjectRoot/SubDir1/SubDir2/File.cpp", 0,
                      llvm::MemoryBuffer::getMemBuffer(""));
  FileSystem->addFile("ProjectRoot/SubDir1/SubDir2/SubDir3/File.cpp", 0,
                      llvm::MemoryBuffer::getMemBuffer(""));

  FileOptionsProvider FileOpt({}, {}, {}, FileSystem);

  TsukiTidyOptions File1Options =
      FileOpt.getOptions("ProjectRoot/SubDir1/File.cpp");
  TsukiTidyOptions File2Options =
      FileOpt.getOptions("ProjectRoot/SubDir1/SubDir2/File.cpp");
  TsukiTidyOptions File3Options =
      FileOpt.getOptions("ProjectRoot/SubDir1/SubDir2/SubDir3/File.cpp");

  ASSERT_TRUE(File1Options.Checks.has_value());
  EXPECT_EQ(*File1Options.Checks, "-*,tsuki-diagnostic-*,readability-*");
  ASSERT_TRUE(File2Options.Checks.has_value());
  EXPECT_EQ(*File2Options.Checks, "bugprone-*,misc-*,tsuki-diagnostic-*");

  // 2 and 3 should use the same config so these should also be the same.
  EXPECT_EQ(File2Options.Checks, File3Options.Checks);
}

} // namespace test
} // namespace tidy
} // namespace tsuki
