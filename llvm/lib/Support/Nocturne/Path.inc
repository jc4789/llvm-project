//===- Nocturne/Path.inc - Nocturne Path Implementation ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Path の API を Nocturne の文書とフォルダーの上に実装する。Nocturne は完全なパス（"C:\a\b"）を受け取り、
// 名前はアプリの今のフォルダー（n_folder）の中で取る。名前は大文字と小文字を区別せずに比べ、与えたとおりに
// 持つ。リンク、所有者、権利は無く、項の id は項がある間、どこへ動いてもその項を名指す。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/MathExtras.h"
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace llvm {
namespace sys {

std::error_code nocturne::completePath(const Twine &Path,
                                       SmallVectorImpl<char> &Result) {
  SmallString<128> Storage;
  StringRef Name = Path.toStringRef(Storage);
  std::string Copy;
  // Path が Result の中を指す時は、書く前にコピーする。
  if (Name.data() >= Result.data() && Name.data() < Result.data() + Result.size()) {
    Copy = Name.str();
    Name = Copy;
  }
  // 取るフォルダーの分だけ長くなる。足りなければ、返った全部の長さで取り直す。
  size_t Capacity = Name.size() + 256;
  for (;;) {
    Result.resize_for_overwrite(Capacity);
    n_result Length =
        n_path_complete(Name.data(), Name.size(), Result.data(), Capacity);
    if (Length < 0) {
      Result.clear();
      return errorCode(Length);
    }
    if (static_cast<size_t>(Length) <= Capacity) {
      Result.truncate(Length);
      return std::error_code();
    }
    Capacity = Length;
  }
}

std::string nocturne::findProgram(StringRef Name) {
  return outText([Name](char *Path, size_t Capacity) {
    return n_find_program(Name.data(), Name.size(), Path, Capacity);
  });
}

namespace {

// fs が読み書きするハンドルについて持つもの（Nocturne.h）。チャネルはメッセージを一つずつ渡すので、メッセージより
// 小さい場所への読みは、残りを後の読みのために持つ。
struct HandleState {
  std::mutex Lock;
  int64_t Kind = 0;      // N_KIND_*
  bool Append = false;   // 書きは文書の終わりへ
  bool Claimed = false;  // lockFile が文書の錠を持つ
  uint64_t Position = 0; // 文書の中
  std::string Message;   // チャネルからのメッセージ。MessageRead まで読んだ
  size_t MessageRead = 0;
};

class HandleStates {
  std::mutex Lock;
  DenseMap<fs::file_t, std::shared_ptr<HandleState>> States;

public:
  // fs が開いた文書。
  void opened(fs::file_t H, bool Append) {
    auto State = std::make_shared<HandleState>();
    State->Kind = N_KIND_DOCUMENT;
    State->Append = Append;
    std::lock_guard<std::mutex> Guard(Lock);
    States[H] = std::move(State);
  }

  // H が開いていなければ null。fs が開かなかったハンドルはアプリが渡されたもので、その文書は終わりに書く。
  std::shared_ptr<HandleState> get(fs::file_t H) {
    std::lock_guard<std::mutex> Guard(Lock);
    std::shared_ptr<HandleState> &State = States[H];
    if (!State) {
      n_result Kind = n_handle_kind(nocturne::handle(H));
      if (Kind < 0) {
        States.erase(H);
        return nullptr;
      }
      State = std::make_shared<HandleState>();
      State->Kind = Kind;
      State->Append = Kind == N_KIND_DOCUMENT;
    }
    return State;
  }

  void forget(fs::file_t H) {
    std::lock_guard<std::mutex> Guard(Lock);
    States.erase(H);
  }
};

// 壊さない：静的なオブジェクトを壊す間にも、流れがここへ書き出す。
HandleStates &handleStates() {
  static HandleStates *States = new HandleStates();
  return *States;
}

} // end anonymous namespace

std::error_code nocturne::write(fs::file_t H, StringRef Data) {
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  n_result R = 0;
  if (State->Kind != N_KIND_DOCUMENT) {
    // Data の全部が一つのメッセージになる。
    if (!Data.empty())
      R = n_channel_send(channel(H),
                         reinterpret_cast<const uint8_t *>(Data.data()),
                         Data.size(), n_handle{-1});
    return R < 0 ? errorCode(R) : std::error_code();
  }
  // 同じ終わりに別のアプリも書きうる：この byte を書き終えるまで、錠がそれを待たせる。
  n_document Document = document(H);
  bool Claim = State->Append && !State->Claimed;
  if (Claim && (R = n_document_claim(Document, 0, N_DOCUMENT_WHOLE,
                                     N_DOCUMENT_CLAIM_KIND_EXCLUSIVE, 1)) < 0)
    return errorCode(R);
  if (State->Append) {
    uint64_t Size = 0;
    if ((R = n_document_size(Document, &Size)) >= 0)
      State->Position = Size;
  }
  while (R >= 0 && !Data.empty()) {
    R = n_document_write_at(Document, State->Position,
                            reinterpret_cast<const uint8_t *>(Data.data()),
                            Data.size());
    if (R == 0)
      R = -N_ERR_IO;
    else if (R > 0) {
      State->Position += R;
      Data = Data.drop_front(R);
    }
  }
  if (Claim)
    n_document_release(Document, 0, N_DOCUMENT_WHOLE);
  return R < 0 ? errorCode(R) : std::error_code();
}

int64_t nocturne::position(fs::file_t H) {
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return -1;
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (State->Kind != N_KIND_DOCUMENT || State->Append)
    return -1;
  return State->Position;
}

std::error_code nocturne::setPosition(fs::file_t H, uint64_t Position) {
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (State->Kind != N_KIND_DOCUMENT || State->Append)
    return make_error_code(errc::invalid_seek);
  State->Position = Position;
  return std::error_code();
}

std::error_code nocturne::close(fs::file_t H) {
  handleStates().forget(H);
  n_result R = n_handle_close(handle(H));
  return R < 0 ? errorCode(R) : std::error_code();
}

namespace fs {

const file_t kInvalidFile = -1;

// 系が言うこのアプリのプログラムの文書（n_program_path）。
std::string getMainExecutable(const char *Argv0, void *MainAddr) {
  return nocturne::outText(n_program_path);
}

TimePoint<> basic_file_status::getLastAccessedTime() const {
  // 項は最後に変わった時刻だけを持つ。
  return getLastModificationTime();
}

TimePoint<> basic_file_status::getLastModificationTime() const {
  return toTimePoint(ModifiedSeconds, ModifiedNanoseconds);
}

UniqueID file_status::getUniqueID() const { return UniqueID(0, EntryID); }

uint32_t file_status::getLinkCount() const { return 1; }

// ボリュームは C: だけ（n_store_space）。
ErrorOr<space_info> disk_space(const Twine &Path) {
  struct n_store_usage Usage = {};
  Usage.bytes = sizeof Usage;
  if (n_result R = n_store_space(&Usage); R < 0)
    return nocturne::errorCode(R);
  space_info Space;
  Space.capacity = Usage.total;
  Space.free = Usage.total - Usage.used;
  Space.available = Usage.available;
  return Space;
}

std::error_code current_path(SmallVectorImpl<char> &Result) {
  sandbox::violationIfEnabled();

  n_result R;
  std::string Folder = nocturne::outText(n_folder, &R);
  if (R < 0)
    return nocturne::errorCode(R);
  Result.assign(Folder.begin(), Folder.end());
  return std::error_code();
}

std::error_code set_current_path(const Twine &Path) {
  sandbox::violationIfEnabled();

  SmallString<128> Storage;
  StringRef Name = Path.toStringRef(Storage);
  n_result R = n_folder_set(Name.data(), Name.size());
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code create_directory(const Twine &Path, bool IgnoreExisting,
                                 perms Perms) {
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  n_result R = n_folder_create(Full.data(), Full.size());
  if (R < 0 && !(R == -N_ERR_EXISTS && IgnoreExisting))
    return nocturne::errorCode(R);
  return std::error_code();
}

// Nocturne にリンクは無い：項の名前は一つ。
std::error_code create_symlink(const Twine &To, const Twine &From) {
  return make_error_code(errc::function_not_supported);
}

std::error_code create_link(const Twine &To, const Twine &From) {
  return make_error_code(errc::function_not_supported);
}

std::error_code create_hard_link(const Twine &To, const Twine &From) {
  return make_error_code(errc::function_not_supported);
}

std::error_code remove(const Twine &Path, bool IgnoreNonExisting) {
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  n_result R = n_entry_remove(Full.data(), Full.size());
  if (R < 0 && !(R == -N_ERR_NOT_FOUND && IgnoreNonExisting))
    return nocturne::errorCode(R);
  return std::error_code();
}

std::error_code is_local(const Twine &Path, bool &Result) {
  sandbox::violationIfEnabled();

  // C: はこの機械の中のボリューム。
  Result = true;
  return std::error_code();
}

std::error_code is_local(int FD, bool &Result) {
  sandbox::violationIfEnabled();

  Result = true;
  return std::error_code();
}

std::error_code rename(const Twine &From, const Twine &To) {
  SmallString<256> FullFrom, FullTo;
  if (std::error_code EC = nocturne::completePath(From, FullFrom))
    return EC;
  if (std::error_code EC = nocturne::completePath(To, FullTo))
    return EC;
  // To にある文書は同じ保存で消える。
  n_result R = n_entry_replace(FullFrom.data(), FullFrom.size(), FullTo.data(),
                               FullTo.size());
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code resize_file(int FD, uint64_t Size) {
  n_result R = n_document_set_size(nocturne::document(FD), Size);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code resize_file_sparse(int FD, uint64_t Size) {
  return resize_file(FD, Size);
}

// パスの項の記録。
static n_result entryInfo(StringRef Full, n_entry &Entry) {
  Entry = {};
  Entry.bytes = sizeof Entry;
  return n_entry_info(Full.data(), Full.size(), &Entry);
}

std::error_code access(const Twine &Path, AccessMode Mode) {
  sandbox::violationIfEnabled();

  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  n_entry Entry;
  n_result R = entryInfo(Full, Entry);
  if (R < 0)
    return nocturne::errorCode(R);
  // プログラムは文書で、フォルダーは走らない。
  if (Mode == AccessMode::Execute && Entry.kind != N_KIND_DOCUMENT)
    return make_error_code(errc::permission_denied);
  return std::error_code();
}

bool can_execute(const Twine &Path) {
  sandbox::violationIfEnabled();

  return !access(Path, AccessMode::Execute);
}

bool equivalent(file_status A, file_status B) {
  assert(status_known(A) && status_known(B));
  // チャネルと装置は項を持たず、id も無い。
  return A.EntryID && A.EntryID == B.EntryID;
}

std::error_code equivalent(const Twine &A, const Twine &B, bool &Result) {
  sandbox::violationIfEnabled();

  file_status StatusA, StatusB;
  if (std::error_code EC = status(A, StatusA))
    return EC;
  if (std::error_code EC = status(B, StatusB))
    return EC;
  Result = equivalent(StatusA, StatusB);
  return std::error_code();
}

void expand_tilde(const Twine &Path, SmallVectorImpl<char> &Dest) {
  // "~" はほかと同じ名前：利用者のフォルダーは path::home_directory が言う。
  Dest.clear();
  Path.toVector(Dest);
}

static file_type entryType(const n_entry &Entry) {
  return Entry.kind == N_KIND_FOLDER ? file_type::directory_file
                                     : file_type::regular_file;
}

static std::error_code fillStatus(n_result R, const n_entry &Entry,
                                  file_status &Result) {
  if (R < 0) {
    std::error_code EC = nocturne::errorCode(R);
    Result = file_status(EC == errc::no_such_file_or_directory
                             ? file_type::file_not_found
                             : file_type::status_error);
    return EC;
  }
  Result = file_status(entryType(Entry), all_all, Entry.id, Entry.modified,
                       Entry.modified_ns, Entry.size);
  return std::error_code();
}

std::error_code status(const Twine &Path, file_status &Result, bool Follow) {
  sandbox::violationIfEnabled();

  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full)) {
    Result = file_status(file_type::status_error);
    return EC;
  }
  n_entry Entry;
  n_result R = entryInfo(Full, Entry);
  return fillStatus(R, Entry, Result);
}

std::error_code status(int FD, file_status &Result) {
  sandbox::violationIfEnabled();

  n_entry Entry = {};
  Entry.bytes = sizeof Entry;
  n_result Kind = n_handle_kind(nocturne::handle(FD));
  if (Kind == N_KIND_DOCUMENT || Kind < 0)
    return fillStatus(
        Kind < 0 ? Kind : n_document_info(nocturne::document(FD), &Entry),
        Entry, Result);
  // チャネルは、ほかの系のパイプと同じく、アプリの入力か出力を運ぶ。
  file_type Type = Kind == N_KIND_CHANNEL  ? file_type::fifo_file
                   : Kind == N_KIND_DEVICE ? file_type::character_file
                   : Kind == N_KIND_FOLDER ? file_type::directory_file
                                           : file_type::type_unknown;
  Result = file_status(Type, all_all, 0, 0, 0, 0);
  return std::error_code();
}

unsigned getUmask() { return 0; }

// どれも読み書きでき、走らせられる。系の項は、権利が何を言っても変更を断る。
std::error_code setPermissions(const Twine &Path, perms Permissions) {
  return std::error_code();
}

std::error_code setPermissions(int FD, perms Permissions) {
  return std::error_code();
}

// 項は変えた時刻だけを持つ（n_document_set_modified）。読んだ時刻は持たない。
std::error_code setLastAccessAndModificationTime(int FD, TimePoint<> AccessTime,
                                                 TimePoint<> ModificationTime) {
  int64_t WallNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                       ModificationTime.time_since_epoch())
                       .count();
  n_result R = n_document_set_modified(nocturne::document(FD), WallNs);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

// 領域は文書の部分のコピーで、作る時に読む。コピーへの変更は文書に届かないので、readwrite の領域は出さない。
// readonly の領域は文書を読むハンドルをマップしたページ（n_document_map）で、頁は触れた時に文書から読む。
std::error_code mapped_file_region::init(int FD, uint64_t Offset, mapmode Mode,
                                         const char *Name) {
  assert(Size != 0);

  if (Mode == readwrite)
    return make_error_code(errc::function_not_supported);
  size_t Bytes = alignTo(Size, alignment());
  n_result Memory = n_memory_reserve(Bytes, 0, N_MEMORY_ACCESS_READ_WRITE, 0);
  if (Memory < 0)
    return nocturne::errorCode(Memory);
  // 文書の終わりの先は 0 と読む。
  n_result R = 0;
  for (size_t Done = 0; Done < Size;) {
    R = n_document_read_at(nocturne::document(FD), Offset + Done,
                           reinterpret_cast<uint8_t *>(Memory) + Done,
                           Size - Done);
    if (R <= 0)
      break;
    Done += R;
  }
  if (R >= 0 && Mode == readonly)
    R = n_memory_protect(Memory, Bytes, N_MEMORY_ACCESS_READ);
  if (R < 0) {
    n_memory_release(Memory, Bytes);
    return nocturne::errorCode(R);
  }
  Mapping = reinterpret_cast<void *>(Memory);
  return std::error_code();
}

mapped_file_region::mapped_file_region(int FD, mapmode Mode, size_t Length,
                                       uint64_t Offset, std::error_code &EC,
                                       const char *Name)
    : Size(Length), Mode(Mode) {
  sandbox::violationIfEnabled();

  EC = init(FD, Offset, Mode, Name);
  if (EC)
    copyFrom(mapped_file_region());
}

void mapped_file_region::unmapImpl() {
  if (Mapping)
    n_memory_release(reinterpret_cast<size_t>(Mapping),
                     alignTo(Size, alignment()));
}

std::error_code mapped_file_region::sync() const {
  // 領域のどれも文書へ戻らない。
  return std::error_code();
}

void mapped_file_region::dontNeedImpl() {}

void mapped_file_region::willNeedImpl() {}

void mapped_file_region::randomAccessImpl() {}

int mapped_file_region::alignment() { return Process::getPageSizeEstimate(); }

namespace {

// 走査を始めた時のフォルダーの項：走査の途中で項を消しても（remove_directories）、残りが続く。
struct FolderListing {
  std::vector<n_entry> Entries;
  size_t Next = 0;
};

} // end anonymous namespace

// フォルダー Folder の全部の項。数を聞いてから場所を用意し、その間に増えていれば取り直す。
static n_result listFolder(StringRef Folder, std::vector<n_entry> &Entries) {
  size_t Capacity = 0;
  for (;;) {
    Entries.assign(Capacity, n_entry{});
    n_result Count = n_folder_list(Folder.data(), Folder.size(), Entries.data(),
                                   Capacity, sizeof(n_entry), 0);
    if (Count < 0)
      return Count;
    if (static_cast<size_t>(Count) <= Capacity) {
      Entries.resize(Count);
      return Count;
    }
    Capacity = Count;
  }
}

std::error_code detail::directory_iterator_construct(detail::DirIterState &It,
                                                     StringRef Path,
                                                     bool FollowSymlinks) {
  sandbox::violationIfEnabled();

  SmallString<256> Folder;
  if (std::error_code EC = nocturne::completePath(Path, Folder))
    return EC;
  auto Listing = std::make_unique<FolderListing>();
  if (n_result R = listFolder(Folder, Listing->Entries); R < 0)
    return nocturne::errorCode(R);

  It.IterationHandle = reinterpret_cast<intptr_t>(Listing.release());
  // replace_filename が置き換えるものを足す。
  SmallString<128> PathWithDot(Path);
  path::append(PathWithDot, ".");
  It.CurrentEntry = directory_entry(PathWithDot.str(), FollowSymlinks);
  return directory_iterator_increment(It);
}

std::error_code detail::directory_iterator_destruct(detail::DirIterState &It) {
  delete reinterpret_cast<FolderListing *>(It.IterationHandle);
  It.IterationHandle = 0;
  It.CurrentEntry = directory_entry();
  return std::error_code();
}

std::error_code detail::directory_iterator_increment(detail::DirIterState &It) {
  sandbox::violationIfEnabled();

  auto &Listing = *reinterpret_cast<FolderListing *>(It.IterationHandle);
  if (Listing.Next == Listing.Entries.size())
    return directory_iterator_destruct(It);
  const n_entry &Entry = Listing.Entries[Listing.Next++];
  // 一覧が status の要るものを持つ：項をもう一度見ることは無い。
  It.CurrentEntry.replace_filename(
      StringRef(Entry.name, strnlen(Entry.name, sizeof Entry.name)),
      entryType(Entry),
      basic_file_status(entryType(Entry), all_all, Entry.modified,
                        Entry.modified_ns, Entry.size));
  return std::error_code();
}

ErrorOr<basic_file_status> directory_entry::status() const { return Status; }

// パスの文書を開く。
static n_result openDocument(StringRef Path, n_document_access Access,
                             n_document &Document) {
  return n_document_open(Path.data(), Path.size(), Access, &Document);
}

std::error_code openFile(const Twine &Name, int &ResultFD,
                         CreationDisposition Disp, FileAccess Access,
                         OpenFlags Flags, unsigned Mode) {
  sandbox::violationIfEnabled();

  ResultFD = kInvalidFile;
  SmallString<256> Path;
  if (std::error_code EC = nocturne::completePath(Name, Path))
    return EC;
  // ほかの系と同じく、足す形はある文書か新しい文書を開く。
  if (Flags & OF_Append)
    Disp = CD_OpenAlways;
  n_document_access Existing = (Access & FA_Write) ? N_DOCUMENT_ACCESS_EDIT
                                                   : N_DOCUMENT_ACCESS_READ;
  n_document Document;
  n_result R = -N_ERR_INVALID;
  switch (Disp) {
  case CD_CreateAlways:
    // 閉じた時に文書の代わりになる新しい中身：それまで、ほかの者は文書を前のまま読む。
    R = openDocument(Path, N_DOCUMENT_ACCESS_REPLACE, Document);
    break;
  case CD_CreateNew:
    R = openDocument(Path, N_DOCUMENT_ACCESS_CREATE, Document);
    break;
  case CD_OpenExisting:
    R = openDocument(Path, Existing, Document);
    break;
  case CD_OpenAlways:
    R = openDocument(Path, Existing, Document);
    if (R == -N_ERR_NOT_FOUND)
      R = openDocument(Path, N_DOCUMENT_ACCESS_CREATE, Document);
    if (R == -N_ERR_EXISTS) // その間に作られた
      R = openDocument(Path, Existing, Document);
    break;
  }
  if (R < 0)
    return nocturne::errorCode(R);
  handleStates().opened(Document.handle, Flags & OF_Append);
  ResultFD = Document.handle;
  return std::error_code();
}

Expected<int> openNativeFile(const Twine &Name, CreationDisposition Disp,
                             FileAccess Access, OpenFlags Flags,
                             unsigned Mode) {
  sandbox::violationIfEnabled();

  int FD;
  std::error_code EC = openFile(Name, FD, Disp, Access, Flags, Mode);
  if (EC)
    return errorCodeToError(EC);
  return FD;
}

std::error_code openFileForRead(const Twine &Name, int &ResultFD,
                                OpenFlags Flags,
                                SmallVectorImpl<char> *RealPath) {
  sandbox::violationIfEnabled();

  std::error_code EC =
      openFile(Name, ResultFD, CD_OpenExisting, FA_Read, Flags, 0);
  if (EC)
    return EC;
  // ほかの系と同じく、得られなければ空のまま。
  if (RealPath)
    (void)real_path(Name, *RealPath);
  return std::error_code();
}

Expected<file_t> openNativeFileForRead(const Twine &Name, OpenFlags Flags,
                                       SmallVectorImpl<char> *RealPath) {
  sandbox::violationIfEnabled();

  file_t ResultFD;
  std::error_code EC = openFileForRead(Name, ResultFD, Flags, RealPath);
  if (EC)
    return errorCodeToError(EC);
  return ResultFD;
}

// アプリの入力、出力、記録：起動元が名指した流れ（n_input ほか）か、渡されなかった流れは kInvalidFile。
static file_t standardStream(n_result (*Get)(n_handle *)) {
  n_handle H;
  return Get(&H) < 0 ? kInvalidFile : H.handle;
}
file_t getStdinHandle() { return standardStream(n_input); }
file_t getStdoutHandle() { return standardStream(n_output); }
file_t getStderrHandle() { return standardStream(n_log); }

// チャネルのメッセージを一続きのバイトとして読む。相手の端が去ると終わる。
static Expected<size_t> readMessages(file_t H, HandleState &State,
                                     MutableArrayRef<char> Buf) {
  if (Buf.empty())
    return 0;
  n_channel Channel = nocturne::channel(H);
  while (State.MessageRead == State.Message.size()) {
    n_handle Attached;
    n_result Read =
        n_channel_receive(Channel, reinterpret_cast<uint8_t *>(Buf.data()),
                          Buf.size(), &Attached, 0);
    if (Read >= 0 && static_cast<size_t>(Read) > Buf.size()) {
      // 場所より大きいメッセージは受けずに大きさが返る：持つ場所へ受け、残りを後の読みに回す。
      State.Message.resize(Read);
      Read = n_channel_receive(
          Channel, reinterpret_cast<uint8_t *>(State.Message.data()),
          State.Message.size(), &Attached, 0);
      if (Read >= 0) {
        State.Message.resize(Read);
        State.MessageRead = 0;
      }
    } else if (Read > 0) {
      if (Attached.handle >= 0)
        n_handle_close(Attached);
      return Read;
    }
    if (Read >= 0 && Attached.handle >= 0)
      n_handle_close(Attached);
    if (Read == -N_ERR_CLOSED)
      return 0;
    if (Read == -N_ERR_NOT_READY) {
      // 閉じた後も、残ったメッセージは受けられる：待ちが closed なら、受けて確かめる。
      Read = n_channel_wait(Channel, N_CLOCK_NEVER);
      if (Read == -N_ERR_CLOSED)
        Read = 0;
    }
    if (Read < 0)
      return errorCodeToError(nocturne::errorCode(Read));
    // 空のメッセージはバイトを持たない：次を待つ。
  }
  size_t Size = std::min(Buf.size(), State.Message.size() - State.MessageRead);
  std::memcpy(Buf.data(), State.Message.data() + State.MessageRead, Size);
  State.MessageRead += Size;
  if (State.MessageRead == State.Message.size()) {
    State.Message.clear();
    State.MessageRead = 0;
  }
  return Size;
}

Expected<size_t> readNativeFile(file_t FD, MutableArrayRef<char> Buf) {
  sandbox::violationIfEnabled();

  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return errorCodeToError(make_error_code(errc::bad_file_descriptor));
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (State->Kind != N_KIND_DOCUMENT)
    return readMessages(FD, *State, Buf);
  n_result Read = n_document_read_at(nocturne::document(FD), State->Position,
                                     reinterpret_cast<uint8_t *>(Buf.data()),
                                     Buf.size());
  if (Read < 0)
    return errorCodeToError(nocturne::errorCode(Read));
  State->Position += Read;
  return Read;
}

Expected<size_t> readNativeFileSlice(file_t FD, MutableArrayRef<char> Buf,
                                     uint64_t Offset) {
  sandbox::violationIfEnabled();

  n_result Read =
      n_document_read_at(nocturne::document(FD), Offset,
                         reinterpret_cast<uint8_t *>(Buf.data()), Buf.size());
  if (Read < 0)
    return errorCodeToError(nocturne::errorCode(Read));
  return Read;
}

// 文書の錠：共有の錠は並んで立ち、排他の錠は一つだけ（n_document_claim）。
static std::error_code claim(int FD, LockKind Kind, bool Wait) {
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  n_result R = n_document_claim(nocturne::document(FD), 0, N_DOCUMENT_WHOLE,
                                Kind == LockKind::Shared
                                    ? N_DOCUMENT_CLAIM_KIND_SHARED
                                    : N_DOCUMENT_CLAIM_KIND_EXCLUSIVE,
                                Wait);
  if (R < 0)
    return nocturne::errorCode(R);
  std::lock_guard<std::mutex> Guard(State->Lock);
  State->Claimed = true;
  return std::error_code();
}

std::error_code tryLockFile(int FD, std::chrono::milliseconds Timeout,
                            LockKind Kind) {
  auto End = std::chrono::steady_clock::now() + Timeout;
  do {
    std::error_code EC = claim(FD, Kind, false);
    if (EC != errc::resource_unavailable_try_again)
      return EC;
    if (Timeout.count() == 0)
      break;
    n_sleep_until(n_clock_after(1000000));
  } while (std::chrono::steady_clock::now() < End);
  return make_error_code(errc::no_lock_available);
}

std::error_code lockFile(int FD, LockKind Kind) { return claim(FD, Kind, true); }

std::error_code unlockFile(int FD) {
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  State->Claimed = false;
  n_result R = n_document_release(nocturne::document(FD), 0, N_DOCUMENT_WHOLE);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code closeFile(file_t &F) {
  sandbox::violationIfEnabled();

  file_t TmpF = F;
  F = kInvalidFile;
  return nocturne::close(TmpF);
}

static std::error_code removeContents(const Twine &Folder, bool IgnoreErrors) {
  std::error_code EC;
  directory_iterator Begin(Folder, EC, false);
  directory_iterator End;
  while (!EC && Begin != End) {
    if (Begin->type() == file_type::directory_file) {
      EC = removeContents(Begin->path(), IgnoreErrors);
      if (EC && !IgnoreErrors)
        return EC;
    }
    EC = fs::remove(Begin->path(), true);
    if (EC && !IgnoreErrors)
      return EC;
    Begin.increment(EC);
  }
  return IgnoreErrors ? std::error_code() : EC;
}

std::error_code remove_directories(const Twine &Path, bool IgnoreErrors) {
  std::error_code EC = removeContents(Path, IgnoreErrors);
  if (!EC)
    EC = fs::remove(Path, true);
  return IgnoreErrors ? std::error_code() : EC;
}

std::error_code real_path(const Twine &Path, SmallVectorImpl<char> &Dest,
                          bool ExpandTilde) {
  sandbox::violationIfEnabled();

  // リンクも "~"（expand_tilde）も無い：本当のパスは完全なパスで、名前はどれも項が持つとおり。
  Dest.clear();
  if (Path.isTriviallyEmpty())
    return std::error_code();
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  const size_t Root = 3; // "<Drive>:\"
  if (Full.size() < Root || Full[1] != ':' || Full[2] != '\\')
    return make_error_code(errc::invalid_argument);
  Dest.append(Full.begin(), Full.begin() + Root);
  for (size_t Start = Root; Start < Full.size();) {
    size_t End = std::min(Full.find('\\', Start), Full.size());
    n_entry Entry;
    if (n_result R = entryInfo(Full.str().take_front(End), Entry); R < 0) {
      Dest.clear();
      return nocturne::errorCode(R);
    }
    if (Dest.size() > Root)
      Dest.push_back('\\');
    Dest.append(Entry.name, Entry.name + strnlen(Entry.name, sizeof Entry.name));
    Start = End + 1;
  }
  return std::error_code();
}

std::error_code readlink(const Twine &Path, SmallVectorImpl<char> &Dest) {
  // どの項もリンクではない。
  Dest.clear();
  return make_error_code(errc::invalid_argument);
}

} // end namespace fs

namespace path {

// 文を書く関数（n_user_folder ほか）が書いたフォルダー。
static bool assignFolder(SmallVectorImpl<char> &Result,
                         n_result (*Get)(char *, size_t)) {
  n_result R;
  std::string Folder = nocturne::outText(Get, &R);
  Result.assign(Folder.begin(), Folder.end());
  return R >= 0;
}

bool home_directory(SmallVectorImpl<char> &Result) {
  return assignFolder(Result, n_user_folder);
}

// プログラムが持つ利用者のデータは C:\Users\<利用者>\ProgramData\<名前>
// （docs/userland.md §2）。LLVM は自分の下のフォルダーを足すので、ここは ProgramData。
bool user_config_directory(SmallVectorImpl<char> &Result) {
  if (!assignFolder(Result, n_user_folder))
    return false;
  append(Result, "ProgramData");
  return true;
}

bool cache_directory(SmallVectorImpl<char> &Result) {
  return user_config_directory(Result);
}

void system_temp_directory(bool ErasedOnReboot, SmallVectorImpl<char> &Result) {
  // このプロセスの一時のフォルダー（n_temp_folder）。
  assignFolder(Result, n_temp_folder);
}

} // end namespace path

} // end namespace sys
} // end namespace llvm
