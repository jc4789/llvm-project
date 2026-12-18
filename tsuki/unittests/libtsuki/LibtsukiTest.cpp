//===- unittests/libtsuki/LibtsukiTest.cpp --- libtsuki tests -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TestUtils.h"
#include "tsuki-c/BuildSystem.h"
#include "tsuki-c/Index.h"
#include "tsuki-c/Rewrite.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include "gtest/gtest.h"
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#define DEBUG_TYPE "libtsuki-test"

TEST(libtsuki, tsuki_parseTranslationUnit2_InvalidArgs) {
  EXPECT_EQ(CXError_InvalidArguments,
            tsuki_parseTranslationUnit2(nullptr, nullptr, nullptr, 0, nullptr,
                                        0, 0, nullptr));
}

TEST(libtsuki, tsuki_createTranslationUnit_InvalidArgs) {
  EXPECT_EQ(nullptr, tsuki_createTranslationUnit(nullptr, nullptr));
}

TEST(libtsuki, tsuki_createTranslationUnit2_InvalidArgs) {
  EXPECT_EQ(CXError_InvalidArguments,
            tsuki_createTranslationUnit2(nullptr, nullptr, nullptr));

  CXTranslationUnit TU = reinterpret_cast<CXTranslationUnit>(1);
  EXPECT_EQ(CXError_InvalidArguments,
            tsuki_createTranslationUnit2(nullptr, nullptr, &TU));
  EXPECT_EQ(nullptr, TU);
}

namespace {
struct TestVFO {
  const char *Contents;
  CXVirtualFileOverlay VFO;

  TestVFO(const char *Contents) : Contents(Contents) {
    VFO = tsuki_VirtualFileOverlay_create(0);
  }

  void map(const char *VPath, const char *RPath) {
    CXErrorCode Err = tsuki_VirtualFileOverlay_addFileMapping(VFO, VPath, RPath);
    EXPECT_EQ(Err, CXError_Success);
  }

  void mapError(const char *VPath, const char *RPath, CXErrorCode ExpErr) {
    CXErrorCode Err = tsuki_VirtualFileOverlay_addFileMapping(VFO, VPath, RPath);
    EXPECT_EQ(Err, ExpErr);
  }

  ~TestVFO() {
    if (Contents) {
      char *BufPtr;
      unsigned BufSize;
      tsuki_VirtualFileOverlay_writeToBuffer(VFO, 0, &BufPtr, &BufSize);
      std::string BufStr(BufPtr, BufSize);
      EXPECT_STREQ(Contents, BufStr.c_str());
      tsuki_free(BufPtr);
    }
    tsuki_VirtualFileOverlay_dispose(VFO);
  }
};
}

TEST(libtsuki, VirtualFileOverlay_Basic) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/virtual\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo.h\",\n"
      "          'external-contents': \"/real/foo.h\"\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/path/virtual/foo.h", "/real/foo.h");
}

TEST(libtsuki, VirtualFileOverlay_Unicode) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/\\u266B\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"\\u2602.h\",\n"
      "          'external-contents': \"/real/\\u2602.h\"\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/path/♫/☂.h", "/real/☂.h");
}

TEST(libtsuki, VirtualFileOverlay_InvalidArgs) {
  TestVFO T(nullptr);
  T.mapError("/path/./virtual/../foo.h", "/real/foo.h",
             CXError_InvalidArguments);
}

TEST(libtsuki, VirtualFileOverlay_RemapDirectories) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/another/dir\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo2.h\",\n"
      "          'external-contents': \"/real/foo2.h\"\n"
      "        }\n"
      "      ]\n"
      "    },\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/virtual/dir\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo1.h\",\n"
      "          'external-contents': \"/real/foo1.h\"\n"
      "        },\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo3.h\",\n"
      "          'external-contents': \"/real/foo3.h\"\n"
      "        },\n"
      "        {\n"
      "          'type': 'directory',\n"
      "          'name': \"in/subdir\",\n"
      "          'contents': [\n"
      "            {\n"
      "              'type': 'file',\n"
      "              'name': \"foo4.h\",\n"
      "              'external-contents': \"/real/foo4.h\"\n"
      "            }\n"
      "          ]\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/path/virtual/dir/foo1.h", "/real/foo1.h");
  T.map("/another/dir/foo2.h", "/real/foo2.h");
  T.map("/path/virtual/dir/foo3.h", "/real/foo3.h");
  T.map("/path/virtual/dir/in/subdir/foo4.h", "/real/foo4.h");
}

TEST(libtsuki, VirtualFileOverlay_CaseInsensitive) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'case-sensitive': 'false',\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/virtual\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo.h\",\n"
      "          'external-contents': \"/real/foo.h\"\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/path/virtual/foo.h", "/real/foo.h");
  tsuki_VirtualFileOverlay_setCaseSensitivity(T.VFO, false);
}

TEST(libtsuki, VirtualFileOverlay_SharedPrefix) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/foo\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"bar\",\n"
      "          'external-contents': \"/real/bar\"\n"
      "        },\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"bar.h\",\n"
      "          'external-contents': \"/real/bar.h\"\n"
      "        }\n"
      "      ]\n"
      "    },\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/foobar\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"baz.h\",\n"
      "          'external-contents': \"/real/baz.h\"\n"
      "        }\n"
      "      ]\n"
      "    },\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foobarbaz.h\",\n"
      "          'external-contents': \"/real/foobarbaz.h\"\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/path/foo/bar.h", "/real/bar.h");
  T.map("/path/foo/bar", "/real/bar");
  T.map("/path/foobar/baz.h", "/real/baz.h");
  T.map("/path/foobarbaz.h", "/real/foobarbaz.h");
}

TEST(libtsuki, VirtualFileOverlay_AdjacentDirectory) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/dir1\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo.h\",\n"
      "          'external-contents': \"/real/foo.h\"\n"
      "        },\n"
      "        {\n"
      "          'type': 'directory',\n"
      "          'name': \"subdir\",\n"
      "          'contents': [\n"
      "            {\n"
      "              'type': 'file',\n"
      "              'name': \"bar.h\",\n"
      "              'external-contents': \"/real/bar.h\"\n"
      "            }\n"
      "          ]\n"
      "        }\n"
      "      ]\n"
      "    },\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/path/dir2\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"baz.h\",\n"
      "          'external-contents': \"/real/baz.h\"\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/path/dir1/foo.h", "/real/foo.h");
  T.map("/path/dir1/subdir/bar.h", "/real/bar.h");
  T.map("/path/dir2/baz.h", "/real/baz.h");
}

TEST(libtsuki, VirtualFileOverlay_TopLevel) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "    {\n"
      "      'type': 'directory',\n"
      "      'name': \"/\",\n"
      "      'contents': [\n"
      "        {\n"
      "          'type': 'file',\n"
      "          'name': \"foo.h\",\n"
      "          'external-contents': \"/real/foo.h\"\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
  T.map("/foo.h", "/real/foo.h");
}

TEST(libtsuki, VirtualFileOverlay_Empty) {
  const char *contents =
      "{\n"
      "  'version': 0,\n"
      "  'roots': [\n"
      "  ]\n"
      "}\n";
  TestVFO T(contents);
}

TEST(libtsuki, ModuleMapDescriptor) {
  const char *Contents =
    "framework module TestFrame {\n"
    "  umbrella header \"TestFrame.h\"\n"
    "\n"
    "  export *\n"
    "  module * { export * }\n"
    "}\n";

  CXModuleMapDescriptor MMD = tsuki_ModuleMapDescriptor_create(0);

  tsuki_ModuleMapDescriptor_setFrameworkModuleName(MMD, "TestFrame");
  tsuki_ModuleMapDescriptor_setUmbrellaHeader(MMD, "TestFrame.h");

  char *BufPtr;
  unsigned BufSize;
  tsuki_ModuleMapDescriptor_writeToBuffer(MMD, 0, &BufPtr, &BufSize);
  std::string BufStr(BufPtr, BufSize);
  EXPECT_STREQ(Contents, BufStr.c_str());
  tsuki_free(BufPtr);
  tsuki_ModuleMapDescriptor_dispose(MMD);
}

// Builds a fake module cache layout used by the prune tests:
//   <CacheDir>/modules.timestamp        (old, so the prune interval passes)
//   <CacheDir>/Bar.pcm                  (old access time, will be pruned)
//   <CacheDir>/ABCDEF/                  (subdir, removed when emptied)
//   <CacheDir>/ABCDEF/Foo.pcm           (old access time, will be pruned)
//   <CacheDir>/123456/                  (subdir, must survive)
//   <CacheDir>/123456/Fresh.pcm         (recent access time, must survive)
class ModuleCachePruneTest : public ::testing::Test {
protected:
  llvm::SmallString<256> CacheDir;
  llvm::SmallString<256> SubDir;
  llvm::SmallString<256> PCMFile;
  llvm::SmallString<256> RootPCMFile;
  llvm::SmallString<256> FreshSubDir;
  llvm::SmallString<256> FreshPCMFile;

  void SetUp() override {
    ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("libtsuki-module-cache",
                                                      CacheDir));

    SubDir = CacheDir;
    llvm::sys::path::append(SubDir, "ABCDEF");
    ASSERT_FALSE(llvm::sys::fs::create_directory(SubDir));

    PCMFile = SubDir;
    llvm::sys::path::append(PCMFile, "Foo.pcm");
    ASSERT_NO_FATAL_FAILURE(writeFileWithOldAccessTime(PCMFile));

    RootPCMFile = CacheDir;
    llvm::sys::path::append(RootPCMFile, "Bar.pcm");
    ASSERT_NO_FATAL_FAILURE(writeFileWithOldAccessTime(RootPCMFile));

    // A recently-accessed .pcm in its own subdir. Pruning must leave both the
    // file and its containing directory alone.
    FreshSubDir = CacheDir;
    llvm::sys::path::append(FreshSubDir, "123456");
    ASSERT_FALSE(llvm::sys::fs::create_directory(FreshSubDir));

    FreshPCMFile = FreshSubDir;
    llvm::sys::path::append(FreshPCMFile, "Fresh.pcm");
    ASSERT_NO_FATAL_FAILURE(writeFile(FreshPCMFile));

    llvm::SmallString<256> ModulesTimestamp(CacheDir);
    llvm::sys::path::append(ModulesTimestamp, "modules.timestamp");
    ASSERT_NO_FATAL_FAILURE(writeFileWithOldAccessTime(ModulesTimestamp));
  }

  void TearDown() override { llvm::sys::fs::remove_directories(CacheDir); }

private:
  static void writeFile(const llvm::Twine &Path) {
    std::error_code EC;
    llvm::raw_fd_ostream OS(Path.str(), EC);
    ASSERT_FALSE(EC);
  }

  static void writeFileWithOldAccessTime(const llvm::Twine &Path) {
    ASSERT_NO_FATAL_FAILURE(writeFile(Path));
    int FD;
    ASSERT_FALSE(llvm::sys::fs::openFileForReadWrite(
        Path, FD, llvm::sys::fs::CD_OpenExisting, llvm::sys::fs::OF_None));
    time_t OldTime = time(nullptr) - 86400;
    ASSERT_FALSE(llvm::sys::fs::setLastAccessAndModificationTime(
        FD, llvm::sys::toTimePoint(OldTime)));
    ::close(FD);
  }
};

TEST_F(ModuleCachePruneTest, Prune) {
  tsuki_ModuleCache_prune(CacheDir.c_str(), /*PruneInterval=*/1,
                          /*PruneAfter=*/1);
  EXPECT_FALSE(llvm::sys::fs::exists(PCMFile));
  EXPECT_FALSE(llvm::sys::fs::exists(RootPCMFile));
  EXPECT_TRUE(llvm::sys::fs::exists(FreshPCMFile));
}

TEST_F(ModuleCachePruneTest, PruneWithCallback) {
  std::vector<std::string> Pruned;
  auto Callback = +[](const char *Path, void *UserData) {
    static_cast<std::vector<std::string> *>(UserData)->emplace_back(Path);
  };

  tsuki_ModuleCache_pruneWithCallback(CacheDir.c_str(), /*PruneInterval=*/1,
                                      /*PruneAfter=*/1, Callback, &Pruned);

  for (const auto &P : Pruned)
    EXPECT_TRUE(llvm::sys::path::is_absolute(P)) << P;
  auto contains = [&](llvm::StringRef Needle) {
    return llvm::is_contained(Pruned, Needle);
  };
  EXPECT_TRUE(contains(PCMFile));
  EXPECT_TRUE(contains(RootPCMFile));
  EXPECT_TRUE(contains(SubDir));

  // The recently-accessed .pcm and its directory must survive, and the
  // callback must not report them.
  EXPECT_TRUE(llvm::sys::fs::exists(FreshPCMFile));
  EXPECT_FALSE(contains(FreshPCMFile));
  EXPECT_FALSE(contains(FreshSubDir));
}

TEST_F(LibtsukiParseTest, GlobalOptions) {
  EXPECT_EQ(tsuki_CXIndex_getGlobalOptions(Index), CXGlobalOpt_None);
}

class LibtsukiIndexOptionsTest : public LibtsukiParseTest {
  virtual void AdjustOptions(CXIndexOptions &Opts) {}

protected:
  void CreateIndex() override {
    CXIndexOptions Opts;
    memset(&Opts, 0, sizeof(Opts));
    Opts.Size = sizeof(CXIndexOptions);
    AdjustOptions(Opts);
    Index = tsuki_createIndexWithOptions(&Opts);
    ASSERT_TRUE(Index);
  }
};

TEST_F(LibtsukiIndexOptionsTest, GlobalOptions) {
  EXPECT_EQ(tsuki_CXIndex_getGlobalOptions(Index), CXGlobalOpt_None);
}

class LibtsukiIndexingEnabledIndexOptionsTest
    : public LibtsukiIndexOptionsTest {
  void AdjustOptions(CXIndexOptions &Opts) override {
    Opts.ThreadBackgroundPriorityForIndexing = CXChoice_Enabled;
  }
};

TEST_F(LibtsukiIndexingEnabledIndexOptionsTest, GlobalOptions) {
  EXPECT_EQ(tsuki_CXIndex_getGlobalOptions(Index),
            CXGlobalOpt_ThreadBackgroundPriorityForIndexing);
}

class LibtsukiIndexingDisabledEditingEnabledIndexOptionsTest
    : public LibtsukiIndexOptionsTest {
  void AdjustOptions(CXIndexOptions &Opts) override {
    Opts.ThreadBackgroundPriorityForIndexing = CXChoice_Disabled;
    Opts.ThreadBackgroundPriorityForEditing = CXChoice_Enabled;
  }
};

TEST_F(LibtsukiIndexingDisabledEditingEnabledIndexOptionsTest, GlobalOptions) {
  EXPECT_EQ(tsuki_CXIndex_getGlobalOptions(Index),
            CXGlobalOpt_ThreadBackgroundPriorityForEditing);
}

class LibtsukiBothEnabledIndexOptionsTest : public LibtsukiIndexOptionsTest {
  void AdjustOptions(CXIndexOptions &Opts) override {
    Opts.ThreadBackgroundPriorityForIndexing = CXChoice_Enabled;
    Opts.ThreadBackgroundPriorityForEditing = CXChoice_Enabled;
  }
};

TEST_F(LibtsukiBothEnabledIndexOptionsTest, GlobalOptions) {
  EXPECT_EQ(tsuki_CXIndex_getGlobalOptions(Index),
            CXGlobalOpt_ThreadBackgroundPriorityForAll);
}

class LibtsukiPreambleStorageTest : public LibtsukiParseTest {
  std::string Main = "main.cpp";

protected:
  std::string PreambleDir;
  void InitializePreambleDir() {
    llvm::SmallString<128> PathBuffer(TestDir);
    llvm::sys::path::append(PathBuffer, "preambles");
    namespace fs = llvm::sys::fs;
    ASSERT_FALSE(fs::create_directory(PathBuffer, false, fs::perms::owner_all));

    PreambleDir = static_cast<std::string>(PathBuffer);
    FilesAndDirsToRemove.insert(PreambleDir);
  }

public:
  void CountPreamblesInPreambleDir(int PreambleCount) {
    // For some reason, the preamble is not created without '\n' before `int`.
    WriteFile(Main, "\nint main() {}");

    TUFlags |= CXTranslationUnit_CreatePreambleOnFirstParse;
    TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0,
                                         nullptr, 0, TUFlags);

    int FileCount = 0;

    namespace fs = llvm::sys::fs;
    std::error_code EC;
    for (fs::directory_iterator File(PreambleDir, EC), FileEnd;
         File != FileEnd && !EC; File.increment(EC)) {
      ++FileCount;

      EXPECT_EQ(File->type(), fs::file_type::regular_file);

      const auto Filename = llvm::sys::path::filename(File->path());
      EXPECT_EQ(Filename.size(), std::strlen("preamble-%%%%%%.pch"));
      EXPECT_TRUE(Filename.starts_with("preamble-"));
      EXPECT_TRUE(Filename.ends_with(".pch"));

      const auto Status = File->status();
      ASSERT_TRUE(Status);
      if (false) {
        // The permissions assertion below fails, because the .pch.tmp file is
        // created with default permissions and replaces the .pch file along
        // with its permissions. Therefore the permissions set in
        // TempPCHFile::create() don't matter in the end.
        EXPECT_EQ(Status->permissions(), fs::owner_read | fs::owner_write);
      }
    }

    EXPECT_EQ(FileCount, PreambleCount);
  }
};

class LibtsukiNotOverriddenPreambleStoragePathTest
    : public LibtsukiPreambleStorageTest {
protected:
  void CreateIndex() override {
    InitializePreambleDir();
    LibtsukiPreambleStorageTest::CreateIndex();
  }
};

class LibtsukiSetPreambleStoragePathTest : public LibtsukiPreambleStorageTest {
  virtual bool StorePreamblesInMemory() { return false; }
  virtual const char *PreambleStoragePath() = 0;

protected:
  void CreateIndex() override {
    InitializePreambleDir();

    CXIndexOptions Opts{};
    Opts.Size = sizeof(CXIndexOptions);
    Opts.StorePreamblesInMemory = StorePreamblesInMemory();
    Opts.PreambleStoragePath = PreambleStoragePath();
    Index = tsuki_createIndexWithOptions(&Opts);
    ASSERT_TRUE(Index);
  }
};

class LibtsukiNullPreambleStoragePathTest
    : public LibtsukiSetPreambleStoragePathTest {
  const char *PreambleStoragePath() override { return nullptr; }
};
class LibtsukiEmptyPreambleStoragePathTest
    : public LibtsukiSetPreambleStoragePathTest {
  const char *PreambleStoragePath() override { return ""; }
};
class LibtsukiPreambleDirPreambleStoragePathTest
    : public LibtsukiSetPreambleStoragePathTest {
  const char *PreambleStoragePath() override { return PreambleDir.c_str(); }
};

class LibtsukiStoreInMemoryNullPreambleStoragePathTest
    : public LibtsukiNullPreambleStoragePathTest {
  bool StorePreamblesInMemory() override { return true; }
};
class LibtsukiStoreInMemoryEmptyPreambleStoragePathTest
    : public LibtsukiEmptyPreambleStoragePathTest {
  bool StorePreamblesInMemory() override { return true; }
};
class LibtsukiStoreInMemoryPreambleDirPreambleStoragePathTest
    : public LibtsukiPreambleDirPreambleStoragePathTest {
  bool StorePreamblesInMemory() override { return true; }
};

TEST_F(LibtsukiNotOverriddenPreambleStoragePathTest, CountPreambles) {
  CountPreamblesInPreambleDir(0);
}
TEST_F(LibtsukiNullPreambleStoragePathTest, CountPreambles) {
  CountPreamblesInPreambleDir(0);
}
TEST_F(LibtsukiEmptyPreambleStoragePathTest, CountPreambles) {
  CountPreamblesInPreambleDir(0);
}
TEST_F(LibtsukiPreambleDirPreambleStoragePathTest, CountPreambles) {
  CountPreamblesInPreambleDir(1);
}
TEST_F(LibtsukiStoreInMemoryNullPreambleStoragePathTest, CountPreambles) {
  CountPreamblesInPreambleDir(0);
}
TEST_F(LibtsukiStoreInMemoryEmptyPreambleStoragePathTest, CountPreambles) {
  CountPreamblesInPreambleDir(0);
}
TEST_F(LibtsukiStoreInMemoryPreambleDirPreambleStoragePathTest,
       CountPreambles) {
  CountPreamblesInPreambleDir(0);
}

TEST_F(LibtsukiParseTest, AllSkippedRanges) {
  std::string Header = "header.h", Main = "main.cpp";
  WriteFile(Header,
    "#ifdef MANGOS\n"
    "printf(\"mmm\");\n"
    "#endif");
  WriteFile(Main,
    "#include \"header.h\"\n"
    "#ifdef KIWIS\n"
    "printf(\"mmm!!\");\n"
    "#endif");

  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0,
                                       nullptr, 0, TUFlags);

  CXSourceRangeList *Ranges = tsuki_getAllSkippedRanges(TsukiTU);
  EXPECT_EQ(2U, Ranges->count);
  
  CXSourceLocation cxl;
  unsigned line;
  cxl = tsuki_getRangeStart(Ranges->ranges[0]);
  tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
  EXPECT_EQ(1U, line);
  cxl = tsuki_getRangeEnd(Ranges->ranges[0]);
  tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
  EXPECT_EQ(3U, line);

  cxl = tsuki_getRangeStart(Ranges->ranges[1]);
  tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
  EXPECT_EQ(2U, line);
  cxl = tsuki_getRangeEnd(Ranges->ranges[1]);
  tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
  EXPECT_EQ(4U, line);

  tsuki_disposeSourceRangeList(Ranges);
}

TEST_F(LibtsukiParseTest, EvaluateChildExpression) {
  std::string Main = "main.m";
  WriteFile(Main, "#define kFOO @\"foo\"\n"
                  "void foobar(void) {\n"
                  " {kFOO;}\n"
                  "}\n");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXCursor C = tsuki_getTranslationUnitCursor(TsukiTU);
  tsuki_visitChildren(
      C,
      [](CXCursor cursor, CXCursor parent,
         CXClientData client_data) -> CXChildVisitResult {
        if (tsuki_getCursorKind(cursor) == CXCursor_FunctionDecl) {
          int numberedStmt = 0;
          tsuki_visitChildren(
              cursor,
              [](CXCursor cursor, CXCursor parent,
                 CXClientData client_data) -> CXChildVisitResult {
                int &numberedStmt = *((int *)client_data);
                if (tsuki_getCursorKind(cursor) == CXCursor_CompoundStmt) {
                  if (numberedStmt) {
                    CXEvalResult RE = tsuki_Cursor_Evaluate(cursor);
                    EXPECT_NE(RE, nullptr);
                    EXPECT_EQ(tsuki_EvalResult_getKind(RE),
                              CXEval_ObjCStrLiteral);
                    tsuki_EvalResult_dispose(RE);
                    return CXChildVisit_Break;
                  }
                  numberedStmt++;
                }
                return CXChildVisit_Recurse;
              },
              &numberedStmt);
          EXPECT_EQ(numberedStmt, 1);
        }
        return CXChildVisit_Continue;
      },
      nullptr);
}

class LibtsukiReparseTest : public LibtsukiParseTest {
public:
  void DisplayDiagnostics() {
    unsigned NumDiagnostics = tsuki_getNumDiagnostics(TsukiTU);
    for (unsigned i = 0; i < NumDiagnostics; ++i) {
      auto Diag = tsuki_getDiagnostic(TsukiTU, i);
      LLVM_DEBUG(llvm::dbgs()
                 << tsuki_getCString(tsuki_formatDiagnostic(
                        Diag, tsuki_defaultDiagnosticDisplayOptions()))
                 << "\n");
      tsuki_disposeDiagnostic(Diag);
    }
  }
  bool ReparseTU(unsigned num_unsaved_files, CXUnsavedFile* unsaved_files) {
    if (tsuki_reparseTranslationUnit(TsukiTU, num_unsaved_files, unsaved_files,
                                     tsuki_defaultReparseOptions(TsukiTU))) {
      LLVM_DEBUG(llvm::dbgs() << "Reparse failed\n");
      return false;
    }
    DisplayDiagnostics();
    return true;
  }
};

TEST_F(LibtsukiReparseTest, FileName) {
  std::string CppName = "main.cpp";
  WriteFile(CppName, "int main() {}");
  TsukiTU = tsuki_parseTranslationUnit(Index, CppName.c_str(), nullptr, 0,
                                       nullptr, 0, TUFlags);
  CXFile cxf = tsuki_getFile(TsukiTU, CppName.c_str());

  CXString cxname = tsuki_getFileName(cxf);
  ASSERT_STREQ(tsuki_getCString(cxname), CppName.c_str());
  tsuki_disposeString(cxname);

  cxname = tsuki_File_tryGetRealPathName(cxf);
  ASSERT_TRUE(llvm::StringRef(tsuki_getCString(cxname)).ends_with("main.cpp"));
  tsuki_disposeString(cxname);
}

TEST_F(LibtsukiReparseTest, Reparse) {
  const char *HeaderTop = "#ifndef H\n#define H\nstruct Foo { int bar;";
  const char *HeaderBottom = "\n};\n#endif\n";
  const char *CppFile = "#include \"HeaderFile.h\"\nint main() {"
                         " Foo foo; foo.bar = 7; foo.baz = 8; }\n";
  std::string HeaderName = "HeaderFile.h";
  std::string CppName = "CppFile.cpp";
  WriteFile(CppName, CppFile);
  WriteFile(HeaderName, std::string(HeaderTop) + HeaderBottom);

  TsukiTU = tsuki_parseTranslationUnit(Index, CppName.c_str(), nullptr, 0,
                                       nullptr, 0, TUFlags);
  EXPECT_EQ(1U, tsuki_getNumDiagnostics(TsukiTU));
  DisplayDiagnostics();

  // Immedaitely reparse.
  ASSERT_TRUE(ReparseTU(0, nullptr /* No unsaved files. */));
  EXPECT_EQ(1U, tsuki_getNumDiagnostics(TsukiTU));

  std::string NewHeaderContents =
      std::string(HeaderTop) + "int baz;" + HeaderBottom;
  WriteFile(HeaderName, NewHeaderContents);

  // Reparse after fix.
  ASSERT_TRUE(ReparseTU(0, nullptr /* No unsaved files. */));
  EXPECT_EQ(0U, tsuki_getNumDiagnostics(TsukiTU));
}

TEST_F(LibtsukiReparseTest, ReparseWithModule) {
  const char *HeaderTop = "#ifndef H\n#define H\nstruct Foo { int bar;";
  const char *HeaderBottom = "\n};\n#endif\n";
  const char *MFile = "#include \"HeaderFile.h\"\nint main() {"
                         " struct Foo foo; foo.bar = 7; foo.baz = 8; }\n";
  const char *ModFile = "module A { header \"HeaderFile.h\" }\n";
  std::string HeaderName = "HeaderFile.h";
  std::string MName = "MFile.m";
  std::string ModName = "module.modulemap";
  WriteFile(MName, MFile);
  WriteFile(HeaderName, std::string(HeaderTop) + HeaderBottom);
  WriteFile(ModName, ModFile);

  // Removing recursively is necessary to delete the module cache.
  RemoveTestDirRecursivelyDuringTeardown = true;
  std::string ModulesCache = std::string("-fmodules-cache-path=") + TestDir;
  const char *Args[] = { "-fmodules", ModulesCache.c_str(),
                         "-I", TestDir.c_str() };
  int NumArgs = std::size(Args);
  TsukiTU = tsuki_parseTranslationUnit(Index, MName.c_str(), Args, NumArgs,
                                       nullptr, 0, TUFlags);
  EXPECT_EQ(1U, tsuki_getNumDiagnostics(TsukiTU));
  DisplayDiagnostics();

  // Immedaitely reparse.
  ASSERT_TRUE(ReparseTU(0, nullptr /* No unsaved files. */));
  EXPECT_EQ(1U, tsuki_getNumDiagnostics(TsukiTU));

  std::string NewHeaderContents =
      std::string(HeaderTop) + "int baz;" + HeaderBottom;
  WriteFile(HeaderName, NewHeaderContents);

  // Reparse after fix.
  ASSERT_TRUE(ReparseTU(0, nullptr /* No unsaved files. */));
  EXPECT_EQ(0U, tsuki_getNumDiagnostics(TsukiTU));
}

TEST_F(LibtsukiReparseTest, tsuki_parseTranslationUnit2FullArgv) {
  // Provide a fake GCC 99.9.9 standard library that always overrides any local
  // GCC installation.
  std::string EmptyFiles[] = {"lib/gcc/arm-linux-gnueabi/99.9.9/crtbegin.o",
                              "include/arm-linux-gnueabi/.keep",
                              "include/c++/99.9.9/vector"};

  for (auto &Name : EmptyFiles)
    WriteFile(Name, "\n");

  std::string Filename = "test.cc";
  WriteFile(Filename, "#include <vector>\n");

  std::string Tsuki = "bin/tsuki";
  WriteFile(Tsuki, "");

  const char *Argv[] = {Tsuki.c_str(), "-target", "arm-linux-gnueabi",
                        "-stdlib=libstdc++", "--gcc-toolchain="};

  EXPECT_EQ(CXError_Success,
            tsuki_parseTranslationUnit2FullArgv(Index, Filename.c_str(), Argv,
                                                std::size(Argv),
                                                nullptr, 0, TUFlags, &TsukiTU));
  EXPECT_EQ(0U, tsuki_getNumDiagnostics(TsukiTU));
  DisplayDiagnostics();
}

class LibtsukiPrintingPolicyTest : public LibtsukiParseTest {
public:
  CXPrintingPolicy Policy = nullptr;

  void SetUp() override {
    LibtsukiParseTest::SetUp();
    std::string File = "file.cpp";
    WriteFile(File, "int i;\n");
    TsukiTU = tsuki_parseTranslationUnit(Index, File.c_str(), nullptr, 0,
                                         nullptr, 0, TUFlags);
    CXCursor TUCursor = tsuki_getTranslationUnitCursor(TsukiTU);
    Policy = tsuki_getCursorPrintingPolicy(TUCursor);
  }
  void TearDown() override {
    tsuki_PrintingPolicy_dispose(Policy);
    LibtsukiParseTest::TearDown();
  }
};

TEST_F(LibtsukiPrintingPolicyTest, SetAndGetProperties) {
  for (unsigned Value = 0; Value < 2; ++Value) {
    for (int I = 0; I < CXPrintingPolicy_LastProperty; ++I) {
      auto Property = static_cast<enum CXPrintingPolicyProperty>(I);

      tsuki_PrintingPolicy_setProperty(Policy, Property, Value);
      EXPECT_EQ(Value, tsuki_PrintingPolicy_getProperty(Policy, Property));
    }
  }
}

TEST_F(LibtsukiReparseTest, PreprocessorSkippedRanges) {
  std::string Header = "header.h", Main = "main.cpp";
  WriteFile(Header,
    "#ifdef MANGOS\n"
    "printf(\"mmm\");\n"
    "#endif");
  WriteFile(Main,
    "#include \"header.h\"\n"
    "#ifdef GUAVA\n"
    "#endif\n"
    "#ifdef KIWIS\n"
    "printf(\"mmm!!\");\n"
    "#endif");

  for (int i = 0; i != 3; ++i) {
    unsigned flags = TUFlags | CXTranslationUnit_PrecompiledPreamble;
    if (i == 2)
      flags |= CXTranslationUnit_CreatePreambleOnFirstParse;

    if (i != 0)
       tsuki_disposeTranslationUnit(TsukiTU);  // dispose from previous iter

    // parse once
    TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0,
                                         nullptr, 0, flags);
    if (i != 0) {
      // reparse
      ASSERT_TRUE(ReparseTU(0, nullptr /* No unsaved files. */));
    }

    // Check all ranges are there
    CXSourceRangeList *Ranges = tsuki_getAllSkippedRanges(TsukiTU);
    EXPECT_EQ(3U, Ranges->count);

    CXSourceLocation cxl;
    unsigned line;
    cxl = tsuki_getRangeStart(Ranges->ranges[0]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(1U, line);
    cxl = tsuki_getRangeEnd(Ranges->ranges[0]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(3U, line);

    cxl = tsuki_getRangeStart(Ranges->ranges[1]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(2U, line);
    cxl = tsuki_getRangeEnd(Ranges->ranges[1]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(3U, line);

    cxl = tsuki_getRangeStart(Ranges->ranges[2]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(4U, line);
    cxl = tsuki_getRangeEnd(Ranges->ranges[2]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(6U, line);

    tsuki_disposeSourceRangeList(Ranges);

    // Check obtaining ranges by each file works
    CXFile cxf = tsuki_getFile(TsukiTU, Header.c_str());
    Ranges = tsuki_getSkippedRanges(TsukiTU, cxf);
    EXPECT_EQ(1U, Ranges->count);
    cxl = tsuki_getRangeStart(Ranges->ranges[0]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(1U, line);
    tsuki_disposeSourceRangeList(Ranges);

    cxf = tsuki_getFile(TsukiTU, Main.c_str());
    Ranges = tsuki_getSkippedRanges(TsukiTU, cxf);
    EXPECT_EQ(2U, Ranges->count);
    cxl = tsuki_getRangeStart(Ranges->ranges[0]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(2U, line);
    cxl = tsuki_getRangeStart(Ranges->ranges[1]);
    tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
    EXPECT_EQ(4U, line);
    tsuki_disposeSourceRangeList(Ranges);
  }
}

class LibtsukiSerializationTest : public LibtsukiParseTest {
public:
  bool SaveAndLoadTU(const std::string &Filename) {
    unsigned options = tsuki_defaultSaveOptions(TsukiTU);
    if (tsuki_saveTranslationUnit(TsukiTU, Filename.c_str(), options) !=
        CXSaveError_None) {
      LLVM_DEBUG(llvm::dbgs() << "Saving failed\n");
      return false;
    }

    tsuki_disposeTranslationUnit(TsukiTU);

    TsukiTU = tsuki_createTranslationUnit(Index, Filename.c_str());

    if (!TsukiTU) {
      LLVM_DEBUG(llvm::dbgs() << "Loading failed\n");
      return false;
    }

    return true;
  }
};

TEST_F(LibtsukiSerializationTest, TokenKindsAreCorrectAfterLoading) {
  // Ensure that "class" is recognized as a keyword token after serializing
  // and reloading the AST, as it is not a keyword for the default LangOptions.
  std::string HeaderName = "test.h";
  WriteFile(HeaderName, "enum class Something {};");

  const char *Argv[] = {"-xc++-header", "-std=c++11"};

  TsukiTU = tsuki_parseTranslationUnit(Index, HeaderName.c_str(), Argv,
                                       std::size(Argv), nullptr,
                                       0, TUFlags);

  auto CheckTokenKinds = [=]() {
    CXSourceRange Range =
        tsuki_getCursorExtent(tsuki_getTranslationUnitCursor(TsukiTU));

    CXToken *Tokens;
    unsigned int NumTokens;
    tsuki_tokenize(TsukiTU, Range, &Tokens, &NumTokens);

    ASSERT_EQ(6u, NumTokens);
    EXPECT_EQ(CXToken_Keyword, tsuki_getTokenKind(Tokens[0]));
    EXPECT_EQ(CXToken_Keyword, tsuki_getTokenKind(Tokens[1]));
    EXPECT_EQ(CXToken_Identifier, tsuki_getTokenKind(Tokens[2]));
    EXPECT_EQ(CXToken_Punctuation, tsuki_getTokenKind(Tokens[3]));
    EXPECT_EQ(CXToken_Punctuation, tsuki_getTokenKind(Tokens[4]));
    EXPECT_EQ(CXToken_Punctuation, tsuki_getTokenKind(Tokens[5]));

    tsuki_disposeTokens(TsukiTU, Tokens, NumTokens);
  };

  CheckTokenKinds();

  std::string ASTName = "test.ast";
  WriteFile(ASTName, "");

  ASSERT_TRUE(SaveAndLoadTU(ASTName));

  CheckTokenKinds();
}

TEST_F(LibtsukiParseTest, tsuki_getVarDeclInitializer) {
  std::string Main = "main.cpp";
  WriteFile(Main, "int foo() { return 5; }; const int a = foo();");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXCursor C = tsuki_getTranslationUnitCursor(TsukiTU);
  tsuki_visitChildren(
      C,
      [](CXCursor cursor, CXCursor parent,
         CXClientData client_data) -> CXChildVisitResult {
        if (tsuki_getCursorKind(cursor) == CXCursor_VarDecl) {
          const CXCursor Initializer = tsuki_Cursor_getVarDeclInitializer(cursor);
          EXPECT_FALSE(tsuki_Cursor_isNull(Initializer));
          CXString Spelling = tsuki_getCursorSpelling(Initializer);
          const char* const SpellingCSstr = tsuki_getCString(Spelling);
          EXPECT_TRUE(SpellingCSstr);
          EXPECT_EQ(std::string(SpellingCSstr), std::string("foo"));
          tsuki_disposeString(Spelling);
          return CXChildVisit_Break;
        }
        return CXChildVisit_Continue;
      },
      nullptr);
}

TEST_F(LibtsukiParseTest, tsuki_hasVarDeclGlobalStorageFalse) {
  std::string Main = "main.cpp";
  WriteFile(Main, "void foo() { int a; }");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXCursor C = tsuki_getTranslationUnitCursor(TsukiTU);
  tsuki_visitChildren(
      C,
      [](CXCursor cursor, CXCursor parent,
         CXClientData client_data) -> CXChildVisitResult {
        if (tsuki_getCursorKind(cursor) == CXCursor_VarDecl) {
          EXPECT_FALSE(tsuki_Cursor_hasVarDeclGlobalStorage(cursor));
          return CXChildVisit_Break;
        }
        return CXChildVisit_Continue;
      },
      nullptr);
}

TEST_F(LibtsukiParseTest, tsuki_Cursor_hasVarDeclGlobalStorageTrue) {
  std::string Main = "main.cpp";
  WriteFile(Main, "int a;");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXCursor C = tsuki_getTranslationUnitCursor(TsukiTU);
  tsuki_visitChildren(
      C,
      [](CXCursor cursor, CXCursor parent,
         CXClientData client_data) -> CXChildVisitResult {
        if (tsuki_getCursorKind(cursor) == CXCursor_VarDecl) {
          EXPECT_TRUE(tsuki_Cursor_hasVarDeclGlobalStorage(cursor));
          return CXChildVisit_Break;
        }
        return CXChildVisit_Continue;
      },
      nullptr);
}

TEST_F(LibtsukiParseTest, tsuki_Cursor_hasVarDeclExternalStorageFalse) {
  std::string Main = "main.cpp";
  WriteFile(Main, "int a;");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXCursor C = tsuki_getTranslationUnitCursor(TsukiTU);
  tsuki_visitChildren(
      C,
      [](CXCursor cursor, CXCursor parent,
         CXClientData client_data) -> CXChildVisitResult {
        if (tsuki_getCursorKind(cursor) == CXCursor_VarDecl) {
          EXPECT_FALSE(tsuki_Cursor_hasVarDeclExternalStorage(cursor));
          return CXChildVisit_Break;
        }
        return CXChildVisit_Continue;
      },
      nullptr);
}

TEST_F(LibtsukiParseTest, tsuki_Cursor_hasVarDeclExternalStorageTrue) {
  std::string Main = "main.cpp";
  WriteFile(Main, "extern int a;");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXCursor C = tsuki_getTranslationUnitCursor(TsukiTU);
  tsuki_visitChildren(
      C,
      [](CXCursor cursor, CXCursor parent,
         CXClientData client_data) -> CXChildVisitResult {
        if (tsuki_getCursorKind(cursor) == CXCursor_VarDecl) {
          EXPECT_TRUE(tsuki_Cursor_hasVarDeclExternalStorage(cursor));
          return CXChildVisit_Break;
        }
        return CXChildVisit_Continue;
      },
      nullptr);
}

TEST_F(LibtsukiParseTest, tsuki_getUnqualifiedTypeRemovesQualifiers) {
  std::string Header = "header.h";
  WriteFile(Header, "void foo1(const int);\n"
                    "void foo2(volatile int);\n"
                    "void foo3(const volatile int);\n"
                    "void foo4(int* const);\n"
                    "void foo5(int* volatile);\n"
                    "void foo6(int* restrict);\n"
                    "void foo7(int* const volatile);\n"
                    "void foo8(int* volatile restrict);\n"
                    "void foo9(int* const restrict);\n"
                    "void foo10(int* const volatile restrict);\n");

  auto is_qualified = [](CXType type) -> bool {
    return tsuki_isConstQualifiedType(type) ||
           tsuki_isVolatileQualifiedType(type) ||
           tsuki_isRestrictQualifiedType(type);
  };

  TsukiTU = tsuki_parseTranslationUnit(Index, Header.c_str(), nullptr, 0,
                                       nullptr, 0, TUFlags);

  Traverse([&is_qualified](CXCursor cursor, CXCursor) {
    if (tsuki_getCursorKind(cursor) == CXCursor_FunctionDecl) {
      CXType arg_type = tsuki_getArgType(tsuki_getCursorType(cursor), 0);
      EXPECT_TRUE(is_qualified(arg_type))
          << "Input data '" << fromCXString(tsuki_getCursorSpelling(cursor))
          << "' first argument does not have a qualified type.";

      CXType unqualified_arg_type = tsuki_getUnqualifiedType(arg_type);
      EXPECT_FALSE(is_qualified(unqualified_arg_type))
          << "The type '" << fromCXString(tsuki_getTypeSpelling(arg_type))
          << "' was not unqualified after a call to tsuki_getUnqualifiedType.";
    }

    return CXChildVisit_Continue;
  });
}

TEST_F(LibtsukiParseTest, tsuki_getNonReferenceTypeRemovesRefQualifiers) {
  std::string Header = "header.h";
  WriteFile(Header, "void foo1(int&);\n"
                    "void foo2(int&&);\n");

  auto is_ref_qualified = [](CXType type) -> bool {
    return (type.kind == CXType_LValueReference) ||
           (type.kind == CXType_RValueReference);
  };

  const char *Args[] = {"-xc++"};
  TsukiTU = tsuki_parseTranslationUnit(Index, Header.c_str(), Args, 1, nullptr,
                                       0, TUFlags);

  Traverse([&is_ref_qualified](CXCursor cursor, CXCursor) {
    if (tsuki_getCursorKind(cursor) == CXCursor_FunctionDecl) {
      CXType arg_type = tsuki_getArgType(tsuki_getCursorType(cursor), 0);
      EXPECT_TRUE(is_ref_qualified(arg_type))
          << "Input data '" << fromCXString(tsuki_getCursorSpelling(cursor))
          << "' first argument does not have a ref-qualified type.";

      CXType non_reference_arg_type = tsuki_getNonReferenceType(arg_type);
      EXPECT_FALSE(is_ref_qualified(non_reference_arg_type))
          << "The type '" << fromCXString(tsuki_getTypeSpelling(arg_type))
          << "' ref-qualifier was not removed after a call to "
             "tsuki_getNonReferenceType.";
    }

    return CXChildVisit_Continue;
  });
}

TEST_F(LibtsukiParseTest, VisitUsingTypeLoc) {
  const char testSource[] = R"cpp(
namespace ns1 {
class Class1
{
    void fun();
};
}

using ns1::Class1;

void Class1::fun() {}
)cpp";
  std::string fileName = "main.cpp";
  WriteFile(fileName, testSource);
  const char *Args[] = {"-xc++"};
  TsukiTU = tsuki_parseTranslationUnit(Index, fileName.c_str(), Args, 1,
                                       nullptr, 0, TUFlags);

  std::optional<CXCursor> typeRefCsr;
  Traverse([&](CXCursor cursor, CXCursor parent) -> CXChildVisitResult {
    if (cursor.kind == CXCursor_TypeRef) {
      typeRefCsr.emplace(cursor);
    }
    return CXChildVisit_Recurse;
  });
  ASSERT_TRUE(typeRefCsr.has_value());
  EXPECT_EQ(fromCXString(tsuki_getCursorSpelling(*typeRefCsr)),
            "class ns1::Class1");
}

TEST_F(LibtsukiParseTest, BinaryOperator) {
  std::string Main = "main.cpp";
  WriteFile(Main, "int foo() { return 5 + 9; }");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  Traverse([](CXCursor cursor, CXCursor parent) -> CXChildVisitResult {
    if (cursor.kind == CXCursor_BinaryOperator) {
      EXPECT_EQ(tsuki_getCursorBinaryOperatorKind(cursor),
                CXBinaryOperator_Add);
      return CXChildVisit_Break;
    }

    return CXChildVisit_Recurse;
  });
}

TEST_F(LibtsukiParseTest, UnaryOperator) {
  std::string Main = "main.cpp";
  WriteFile(Main, "int foo() { int a = 5; return a++; }");
  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  Traverse([](CXCursor cursor, CXCursor parent) -> CXChildVisitResult {
    if (cursor.kind == CXCursor_UnaryOperator) {
      EXPECT_EQ(tsuki_getCursorUnaryOperatorKind(cursor),
                CXUnaryOperator_PostInc);
      return CXChildVisit_Break;
    }

    return CXChildVisit_Recurse;
  });
}

TEST_F(LibtsukiParseTest, VisitStaticAssertDecl_noMessage) {
  const char testSource[] = R"cpp(static_assert(true))cpp";
  std::string fileName = "main.cpp";
  WriteFile(fileName, testSource);
  const char *Args[] = {"-xc++"};
  TsukiTU = tsuki_parseTranslationUnit(Index, fileName.c_str(), Args, 1,
                                       nullptr, 0, TUFlags);

  std::optional<CXCursor> staticAssertCsr;
  Traverse([&](CXCursor cursor, CXCursor parent) -> CXChildVisitResult {
    if (cursor.kind == CXCursor_StaticAssert) {
      staticAssertCsr.emplace(cursor);
      return CXChildVisit_Break;
    }
    return CXChildVisit_Recurse;
  });
  ASSERT_TRUE(staticAssertCsr.has_value());
  Traverse(*staticAssertCsr, [](CXCursor cursor, CXCursor parent) {
    EXPECT_EQ(cursor.kind, CXCursor_CXXBoolLiteralExpr);
    return CXChildVisit_Break;
  });
  EXPECT_EQ(fromCXString(tsuki_getCursorSpelling(*staticAssertCsr)), "");
}

TEST_F(LibtsukiParseTest, VisitStaticAssertDecl_exprMessage) {
  const char testSource[] = R"cpp(
template <unsigned s>
constexpr unsigned size(const char (&)[s])
{
    return s - 1;
}

struct Message {
    static constexpr char message[] = "Hello World!";
    constexpr const char* data() const { return message;}
    constexpr unsigned size() const
    {
        return ::size(message);
    }
};
Message message;
static_assert(true, message);
)cpp";
  std::string fileName = "main.cpp";
  WriteFile(fileName, testSource);
  const char *Args[] = {"-xc++", "-std=c++26"};
  TsukiTU = tsuki_parseTranslationUnit(Index, fileName.c_str(), Args,
                                       std::size(Args), nullptr, 0, TUFlags);
  ASSERT_EQ(tsuki_getNumDiagnostics(TsukiTU), 0u);
  std::optional<CXCursor> staticAssertCsr;
  Traverse([&](CXCursor cursor, CXCursor parent) -> CXChildVisitResult {
    if (cursor.kind == CXCursor_StaticAssert) {
      staticAssertCsr.emplace(cursor);
    }
    return CXChildVisit_Continue;
  });
  ASSERT_TRUE(staticAssertCsr.has_value());
  int argCnt = 0;
  Traverse(*staticAssertCsr, [&argCnt](CXCursor cursor, CXCursor parent) {
    switch (argCnt) {
    case 0:
      EXPECT_EQ(cursor.kind, CXCursor_CXXBoolLiteralExpr);
      break;
    case 1:
      EXPECT_EQ(cursor.kind, CXCursor_DeclRefExpr);
      break;
    }
    ++argCnt;
    return CXChildVisit_Continue;
  });
  ASSERT_EQ(argCnt, 2);
  EXPECT_EQ(fromCXString(tsuki_getCursorSpelling(*staticAssertCsr)), "");
}

TEST_F(LibtsukiParseTest, ExposesAnnotateArgs) {
  const char testSource[] = R"cpp(
[[tsuki::annotate("category", 42)]]
void func() {}
)cpp";
  std::string fileName = "main.cpp";
  WriteFile(fileName, testSource);

  const char *Args[] = {"-xc++"};
  TsukiTU = tsuki_parseTranslationUnit(Index, fileName.c_str(), Args, 1,
                                       nullptr, 0, TUFlags);

  int attrCount = 0;

  Traverse(
      [&attrCount](CXCursor cursor, CXCursor parent) -> CXChildVisitResult {
        if (cursor.kind == CXCursor_AnnotateAttr) {
          int childCount = 0;
          tsuki_visitChildren(
              cursor,
              [](CXCursor child, CXCursor,
                 CXClientData data) -> CXChildVisitResult {
                int *pcount = static_cast<int *>(data);

                // we only expect one argument here, so bail otherwise
                EXPECT_EQ(*pcount, 0);

                auto *result = tsuki_Cursor_Evaluate(child);
                EXPECT_NE(result, nullptr);
                EXPECT_EQ(tsuki_EvalResult_getAsInt(result), 42);
                tsuki_EvalResult_dispose(result);

                ++*pcount;

                return CXChildVisit_Recurse;
              },
              &childCount);
          attrCount++;
          return CXChildVisit_Continue;
        }
        return CXChildVisit_Recurse;
      });

  EXPECT_EQ(attrCount, 1);
}

TEST_F(LibtsukiParseTest, tsuki_getSpellingLocation) {
  std::string fileName = "main.c";
  WriteFile(fileName, "#define X(value) int x = value;\nX(42)\n");

  TsukiTU = tsuki_parseTranslationUnit(Index, fileName.c_str(), nullptr, 0,
                                       nullptr, 0, TUFlags);

  int declarationCount = 0;
  Traverse([&declarationCount](CXCursor cursor,
                               CXCursor parent) -> CXChildVisitResult {
    if (cursor.kind == CXCursor_VarDecl) {
      declarationCount++;

      CXSourceLocation cxl = tsuki_getCursorLocation(cursor);
      unsigned line;

      // We expect tsuki_getFileLocation to return the expansion location,
      // whereas tsuki_getSpellingLocation should resolve the macro expansion
      // and return the location of the macro definition.
      tsuki_getFileLocation(cxl, nullptr, &line, nullptr, nullptr);
      EXPECT_EQ(line, 2U);
      tsuki_getSpellingLocation(cxl, nullptr, &line, nullptr, nullptr);
      EXPECT_EQ(line, 1U);
    }

    return CXChildVisit_Recurse;
  });

  EXPECT_EQ(declarationCount, 1);
}

class LibtsukiRewriteTest : public LibtsukiParseTest {
public:
  CXRewriter Rew = nullptr;
  std::string Filename;
  CXFile File = nullptr;

  void SetUp() override {
    LibtsukiParseTest::SetUp();
    Filename = "file.cpp";
    WriteFile(Filename, "int main() { return 0; }");
    TsukiTU = tsuki_parseTranslationUnit(Index, Filename.c_str(), nullptr, 0,
                                         nullptr, 0, TUFlags);
    Rew = tsuki_CXRewriter_create(TsukiTU);
    File = tsuki_getFile(TsukiTU, Filename.c_str());
  }
  void TearDown() override {
    tsuki_CXRewriter_dispose(Rew);
    LibtsukiParseTest::TearDown();
  }
};

static std::string getFileContent(const std::string& Filename) {
  std::ifstream RewrittenFile(Filename);
  std::string RewrittenFileContent;
  std::string Line;
  while (std::getline(RewrittenFile, Line)) {
    if (RewrittenFileContent.empty())
      RewrittenFileContent = Line;
    else {
      RewrittenFileContent += "\n" + Line;
    }
  }
  return RewrittenFileContent;
}

TEST_F(LibtsukiRewriteTest, RewriteReplace) {
  CXSourceLocation B = tsuki_getLocation(TsukiTU, File, 1, 5);
  CXSourceLocation E = tsuki_getLocation(TsukiTU, File, 1, 9);
  CXSourceRange Rng	= tsuki_getRange(B, E);

  tsuki_CXRewriter_replaceText(Rew, Rng, "MAIN");

  ASSERT_EQ(tsuki_CXRewriter_overwriteChangedFiles(Rew), 0);
  EXPECT_EQ(getFileContent(Filename), "int MAIN() { return 0; }");
}

TEST_F(LibtsukiRewriteTest, RewriteReplaceShorter) {
  CXSourceLocation B = tsuki_getLocation(TsukiTU, File, 1, 5);
  CXSourceLocation E = tsuki_getLocation(TsukiTU, File, 1, 9);
  CXSourceRange Rng	= tsuki_getRange(B, E);

  tsuki_CXRewriter_replaceText(Rew, Rng, "foo");

  ASSERT_EQ(tsuki_CXRewriter_overwriteChangedFiles(Rew), 0);
  EXPECT_EQ(getFileContent(Filename), "int foo() { return 0; }");
}

TEST_F(LibtsukiRewriteTest, RewriteReplaceLonger) {
  CXSourceLocation B = tsuki_getLocation(TsukiTU, File, 1, 5);
  CXSourceLocation E = tsuki_getLocation(TsukiTU, File, 1, 9);
  CXSourceRange Rng	= tsuki_getRange(B, E);

  tsuki_CXRewriter_replaceText(Rew, Rng, "patatino");

  ASSERT_EQ(tsuki_CXRewriter_overwriteChangedFiles(Rew), 0);
  EXPECT_EQ(getFileContent(Filename), "int patatino() { return 0; }");
}

TEST_F(LibtsukiRewriteTest, RewriteInsert) {
  CXSourceLocation Loc = tsuki_getLocation(TsukiTU, File, 1, 5);

  tsuki_CXRewriter_insertTextBefore(Rew, Loc, "ro");

  ASSERT_EQ(tsuki_CXRewriter_overwriteChangedFiles(Rew), 0);
  EXPECT_EQ(getFileContent(Filename), "int romain() { return 0; }");
}

TEST_F(LibtsukiRewriteTest, RewriteRemove) {
  CXSourceLocation B = tsuki_getLocation(TsukiTU, File, 1, 5);
  CXSourceLocation E = tsuki_getLocation(TsukiTU, File, 1, 9);
  CXSourceRange Rng	= tsuki_getRange(B, E);

  tsuki_CXRewriter_removeText(Rew, Rng);

  ASSERT_EQ(tsuki_CXRewriter_overwriteChangedFiles(Rew), 0);
  EXPECT_EQ(getFileContent(Filename), "int () { return 0; }");
}

TEST_F(LibtsukiParseTest, FileEqual) {
  std::string AInc = "a.inc", BInc = "b.inc", Main = "main.cpp";
  WriteFile(Main, "int a[] = {\n"
                  "    #include \"a.inc\"\n"
                  "};\n"
                  "int b[] = {\n"
                  "    #include \"b.inc\"\n"
                  "};");
  WriteFile(AInc, "1,2,3");
  WriteFile(BInc, "1,2,3");

  TsukiTU = tsuki_parseTranslationUnit(Index, Main.c_str(), nullptr, 0, nullptr,
                                       0, TUFlags);

  CXFile AFile = tsuki_getFile(TsukiTU, AInc.c_str()),
         AFile2 = tsuki_getFile(TsukiTU, AInc.c_str()),
         BFile = tsuki_getFile(TsukiTU, BInc.c_str()),
         MainFile = tsuki_getFile(TsukiTU, Main.c_str());

  ASSERT_FALSE(tsuki_File_isEqual(MainFile, AFile));
  ASSERT_FALSE(tsuki_File_isEqual(AFile, BFile));
  ASSERT_TRUE(tsuki_File_isEqual(AFile, AFile2));
}

TEST_F(LibtsukiParseTest, FileEqualInMemory) {
  std::string AInc = "a.inc", BInc = "b.inc", Main = "main.cpp";
  MapUnsavedFile(Main, "int a[] = {\n"
                       "    #include \"a.inc\"\n"
                       "};\n"
                       "int b[] = {\n"
                       "    #include \"b.inc\"\n"
                       "};");
  MapUnsavedFile(AInc, "1,2,3");
  MapUnsavedFile(BInc, "1,2,3");

  TsukiTU = tsuki_parseTranslationUnit(Index, UnsavedFiles[0].Filename, nullptr,
                                       0, &UnsavedFiles.front(),
                                       UnsavedFiles.size(), TUFlags);

  CXFile AFile = tsuki_getFile(TsukiTU, UnsavedFiles[1].Filename),
         AFile2 = tsuki_getFile(TsukiTU, UnsavedFiles[1].Filename),
         BFile = tsuki_getFile(TsukiTU, UnsavedFiles[2].Filename),
         MainFile = tsuki_getFile(TsukiTU, UnsavedFiles[0].Filename);

  ASSERT_FALSE(tsuki_File_isEqual(MainFile, AFile));
  ASSERT_FALSE(tsuki_File_isEqual(AFile, BFile));
  ASSERT_TRUE(tsuki_File_isEqual(AFile, AFile2));
}
