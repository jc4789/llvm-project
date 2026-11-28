//===- Nocturne/Path.inc - Nocturne Path Implementation ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Path API on Nocturne's documents and folders.
// Nocturne takes complete paths ("C:\a\b"); a name is taken inside the app's
// folder (n_folder). Names compare without regard to case and are
// kept as they were given. There are no links, owners or permissions, and an
// entry's id identifies it for as long as it exists, wherever it moves.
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

namespace llvm {
namespace sys {

std::error_code nocturne::completePath(const Twine &Path,
                                       SmallVectorImpl<char> &Result) {
  SmallString<128> Storage;
  StringRef Name = Path.toNullTerminatedStringRef(Storage);
  // The folder it is taken in adds to its length; doubling finds room.
  size_t Capacity = Name.size() + 256;
  for (;;) {
    Result.resize_for_overwrite(Capacity);
    n_result Length = n_path_complete(Name.data(), Result.data(), Capacity);
    if (Length >= 0) {
      Result.truncate(Length); // the nul after it stays
      return std::error_code();
    }
    if (Length != -KABI_ERR_TOO_LARGE) {
      Result.clear();
      return errorCode(Length);
    }
    Capacity *= 2;
  }
}

std::string nocturne::findProgram(StringRef Name) {
  std::string NameStr = Name.str();
  char Program[4096];
  if (!find_program(NameStr.c_str(), Program, sizeof(Program)))
    return std::string();
  return Program;
}

namespace {

// What fs keeps for a handle it reads or writes (Nocturne.h). A channel gives
// a message whole, so a read with less room than the message keeps the rest
// for the reads after it.
struct HandleState {
  std::mutex Lock;
  int64_t Kind = 0;      // KABI_KIND_*
  bool Append = false;   // writes go to the document's end
  bool Claimed = false;  // lockFile holds the document's claim
  uint64_t Position = 0; // in a document
  std::string Message;   // from a channel, read up to MessageRead
  size_t MessageRead = 0;
};

class HandleStates {
  std::mutex Lock;
  DenseMap<fs::file_t, std::shared_ptr<HandleState>> States;

public:
  // A document fs opened.
  void opened(fs::file_t H, bool Append) {
    auto State = std::make_shared<HandleState>();
    State->Kind = KABI_KIND_DOCUMENT;
    State->Append = Append;
    std::lock_guard<std::mutex> Guard(Lock);
    States[H] = std::move(State);
  }

  // Null when H is not open. A handle fs did not open is one the app was
  // given: a document of it is written at its end.
  std::shared_ptr<HandleState> get(fs::file_t H) {
    std::lock_guard<std::mutex> Guard(Lock);
    std::shared_ptr<HandleState> &State = States[H];
    if (!State) {
      n_result Kind = n_handle_kind(H);
      if (Kind < 0) {
        States.erase(H);
        return nullptr;
      }
      State = std::make_shared<HandleState>();
      State->Kind = Kind;
      State->Append = Kind == KABI_KIND_DOCUMENT;
    }
    return State;
  }

  void forget(fs::file_t H) {
    std::lock_guard<std::mutex> Guard(Lock);
    States.erase(H);
  }
};

// Never destroyed: streams flush into it while static objects are destroyed.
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
  if (State->Kind != KABI_KIND_DOCUMENT) {
    while (R >= 0 && !Data.empty()) {
      R = n_channel_send(H, Data.data(), Data.size(), -1);
      if (R == 0)
        R = -KABI_ERR_IO;
      else if (R > 0)
        Data = Data.drop_front(R);
    }
    return R < 0 ? errorCode(R) : std::error_code();
  }
  // Another app may write at the same end: the claim keeps it out until these
  // bytes are there.
  bool Claim = State->Append && !State->Claimed;
  if (Claim && (R = n_document_claim(H, KABI_CLAIM_EXCLUSIVE, true)) < 0)
    return errorCode(R);
  if (State->Append && (R = n_document_size(H)) >= 0)
    State->Position = R;
  while (R >= 0 && !Data.empty()) {
    R = n_document_write_at(H, State->Position, Data.data(), Data.size());
    if (R == 0)
      R = -KABI_ERR_IO;
    else if (R > 0) {
      State->Position += R;
      Data = Data.drop_front(R);
    }
  }
  if (Claim)
    n_document_release(H);
  return R < 0 ? errorCode(R) : std::error_code();
}

int64_t nocturne::position(fs::file_t H) {
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return -1;
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (State->Kind != KABI_KIND_DOCUMENT || State->Append)
    return -1;
  return State->Position;
}

std::error_code nocturne::setPosition(fs::file_t H, uint64_t Position) {
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (State->Kind != KABI_KIND_DOCUMENT || State->Append)
    return make_error_code(errc::invalid_seek);
  State->Position = Position;
  return std::error_code();
}

std::error_code nocturne::close(fs::file_t H) {
  handleStates().forget(H);
  n_result R = n_handle_close(H);
  return R < 0 ? errorCode(R) : std::error_code();
}

namespace fs {

const file_t kInvalidFile = -1;

std::string getMainExecutable(const char *Argv0, void *MainAddr) {
  // Nocturne does not tell an app where its program is: it is the one its
  // name finds, as it did when the app was launched.
  return Argv0 ? nocturne::findProgram(Argv0) : std::string();
}

TimePoint<> basic_file_status::getLastAccessedTime() const {
  // An entry records only when it last changed.
  return getLastModificationTime();
}

TimePoint<> basic_file_status::getLastModificationTime() const {
  return toTimePoint(ModifiedSeconds, ModifiedNanoseconds);
}

UniqueID file_status::getUniqueID() const { return UniqueID(0, EntryID); }

uint32_t file_status::getLinkCount() const { return 1; }

ErrorOr<space_info> disk_space(const Twine &Path) {
  return make_error_code(errc::function_not_supported);
}

std::error_code current_path(SmallVectorImpl<char> &Result) {
  sandbox::violationIfEnabled();

  return nocturne::completePath(".", Result);
}

std::error_code set_current_path(const Twine &Path) {
  sandbox::violationIfEnabled();

  SmallString<128> Storage;
  n_result R = n_folder_set(Path.toNullTerminatedStringRef(Storage).data());
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code create_directory(const Twine &Path, bool IgnoreExisting,
                                 perms Perms) {
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  n_result R = n_folder_create(Full.data());
  if (R < 0 && !(R == -KABI_ERR_EXISTS && IgnoreExisting))
    return nocturne::errorCode(R);
  return std::error_code();
}

// Nocturne has no links: an entry has one name.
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
  n_result R = n_entry_remove(Full.data());
  if (R < 0 && !(R == -KABI_ERR_NOT_FOUND && IgnoreNonExisting))
    return nocturne::errorCode(R);
  return std::error_code();
}

std::error_code is_local(const Twine &Path, bool &Result) {
  sandbox::violationIfEnabled();

  // C: is the one volume, and it is in the computer.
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
  // A document already at To goes in the same commit.
  n_result R = n_entry_replace(FullFrom.data(), FullTo.data());
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code resize_file(int FD, uint64_t Size) {
  n_result R = n_document_set_size(FD, Size);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code resize_file_sparse(int FD, uint64_t Size) {
  return resize_file(FD, Size);
}

std::error_code access(const Twine &Path, AccessMode Mode) {
  sandbox::violationIfEnabled();

  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  kabi_entry Entry;
  n_result R = n_entry_info(Full.data(), &Entry);
  if (R < 0)
    return nocturne::errorCode(R);
  // A program is a document; a folder is never run.
  if (Mode == AccessMode::Execute && Entry.kind != KABI_KIND_DOCUMENT)
    return make_error_code(errc::permission_denied);
  return std::error_code();
}

bool can_execute(const Twine &Path) {
  sandbox::violationIfEnabled();

  return !access(Path, AccessMode::Execute);
}

bool equivalent(file_status A, file_status B) {
  assert(status_known(A) && status_known(B));
  // A channel or a device has no entry, so no id.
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
  // "~" is a name like any other: the user's folder comes from the
  // accounts service (path::home_directory).
  Dest.clear();
  Path.toVector(Dest);
}

static file_type entryType(const kabi_entry &Entry) {
  return Entry.kind == KABI_KIND_FOLDER ? file_type::directory_file
                                     : file_type::regular_file;
}

static std::error_code fillStatus(n_result R, const kabi_entry &Entry,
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
  kabi_entry Entry;
  return fillStatus(n_entry_info(Full.data(), &Entry), Entry, Result);
}

std::error_code status(int FD, file_status &Result) {
  sandbox::violationIfEnabled();

  kabi_entry Entry;
  n_result Kind = n_handle_kind(FD);
  if (Kind == KABI_KIND_DOCUMENT || Kind < 0)
    return fillStatus(Kind < 0 ? Kind : n_document_info(FD, &Entry), Entry,
                      Result);
  // A channel carries an app's input or output, as a pipe does elsewhere.
  file_type Type = Kind == KABI_KIND_CHANNEL  ? file_type::fifo_file
                   : Kind == KABI_KIND_DEVICE ? file_type::character_file
                   : Kind == KABI_KIND_FOLDER ? file_type::directory_file
                                           : file_type::type_unknown;
  Result = file_status(Type, all_all, 0, 0, 0, 0);
  return std::error_code();
}

unsigned getUmask() { return 0; }

// Everything may be read, written and run; the system's own entries refuse
// changes whatever their permissions would say.
std::error_code setPermissions(const Twine &Path, perms Permissions) {
  return std::error_code();
}

std::error_code setPermissions(int FD, perms Permissions) {
  return std::error_code();
}

std::error_code setLastAccessAndModificationTime(int FD, TimePoint<> AccessTime,
                                                 TimePoint<> ModificationTime) {
  // An entry's time is when it was last changed, and only the system sets it.
  return make_error_code(errc::function_not_supported);
}

// A document cannot be mapped: a region holds a copy of its part, read when
// it is made. Changes to that copy never reach the document, so a readwrite
// region is not offered.
std::error_code mapped_file_region::init(int FD, uint64_t Offset, mapmode Mode,
                                         const char *Name) {
  assert(Size != 0);

  if (Mode == readwrite)
    return make_error_code(errc::function_not_supported);
  size_t Bytes = alignTo(Size, alignment());
  void *Memory;
  n_result R = n_memory_reserve(Bytes, 0, KABI_MEMORY_READ_WRITE, 0, &Memory);
  if (R < 0)
    return nocturne::errorCode(R);
  // Past the document's end, the region reads as zero.
  for (size_t Done = 0; Done < Size;) {
    R = n_document_read_at(FD, Offset + Done,
                           static_cast<char *>(Memory) + Done, Size - Done);
    if (R <= 0)
      break;
    Done += R;
  }
  if (R >= 0 && Mode == readonly)
    R = n_memory_protect(Memory, Bytes, KABI_MEMORY_READ);
  if (R < 0) {
    n_memory_release(Memory, Bytes);
    return nocturne::errorCode(R);
  }
  Mapping = Memory;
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
    n_memory_release(Mapping, alignTo(Size, alignment()));
}

std::error_code mapped_file_region::sync() const {
  // Nothing of a region goes back to its document.
  return std::error_code();
}

void mapped_file_region::dontNeedImpl() {}

void mapped_file_region::willNeedImpl() {}

void mapped_file_region::randomAccessImpl() {}

int mapped_file_region::alignment() { return Process::getPageSizeEstimate(); }

namespace {

// A folder's entries as they were when the iteration began: removing entries
// while going through them (remove_directories) leaves the rest to come.
struct FolderListing {
  kabi_entry *Entries = nullptr;
  size_t Count = 0, Next = 0;

  ~FolderListing() { std::free(Entries); }
};

} // end anonymous namespace

std::error_code detail::directory_iterator_construct(detail::DirIterState &It,
                                                     StringRef Path,
                                                     bool FollowSymlinks) {
  sandbox::violationIfEnabled();

  SmallString<256> Folder;
  if (std::error_code EC = nocturne::completePath(Path, Folder))
    return EC;
  auto Listing = std::make_unique<FolderListing>();
  n_result Count = n_folder_entries(Folder.data(), &Listing->Entries);
  if (Count < 0)
    return nocturne::errorCode(Count);
  Listing->Count = Count;

  It.IterationHandle = reinterpret_cast<intptr_t>(Listing.release());
  // Add something for replace_filename to replace.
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
  if (Listing.Next == Listing.Count)
    return directory_iterator_destruct(It);
  const kabi_entry &Entry = Listing.Entries[Listing.Next++];
  // The listing has what status needs: there is no other look at the entry.
  It.CurrentEntry.replace_filename(
      Entry.name, entryType(Entry),
      basic_file_status(entryType(Entry), all_all, Entry.modified,
                        Entry.modified_ns, Entry.size));
  return std::error_code();
}

ErrorOr<basic_file_status> directory_entry::status() const { return Status; }

std::error_code openFile(const Twine &Name, int &ResultFD,
                         CreationDisposition Disp, FileAccess Access,
                         OpenFlags Flags, unsigned Mode) {
  sandbox::violationIfEnabled();

  ResultFD = kInvalidFile;
  SmallString<256> Path;
  if (std::error_code EC = nocturne::completePath(Name, Path))
    return EC;
  // As elsewhere, appending opens the document that is there, or a new one.
  if (Flags & OF_Append)
    Disp = CD_OpenAlways;
  int Existing = (Access & FA_Write) ? KABI_DOCUMENT_EDIT : KABI_DOCUMENT_READ;
  n_handle H = -KABI_ERR_INVALID;
  switch (Disp) {
  case CD_CreateAlways:
    // New content that takes the document's place when it is closed: until
    // then, everyone else reads the document as it was.
    H = n_document_open(Path.data(), KABI_DOCUMENT_REPLACE);
    break;
  case CD_CreateNew:
    H = n_document_open(Path.data(), KABI_DOCUMENT_CREATE);
    break;
  case CD_OpenExisting:
    H = n_document_open(Path.data(), Existing);
    break;
  case CD_OpenAlways:
    H = n_document_open(Path.data(), Existing);
    if (H == -KABI_ERR_NOT_FOUND)
      H = n_document_open(Path.data(), KABI_DOCUMENT_CREATE);
    if (H == -KABI_ERR_EXISTS) // made meanwhile
      H = n_document_open(Path.data(), Existing);
    break;
  }
  if (H < 0)
    return nocturne::errorCode(H);
  handleStates().opened(H, Flags & OF_Append);
  ResultFD = H;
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
      openFile(Name, ResultFD, CD_OpenExisting, FA_Read, Flags, 0666);
  if (EC)
    return EC;
  // Left empty when it cannot be had, as elsewhere.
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

// The app's input, output and log: the streams its launcher named (struct
// kabi_start, n_input and the others), or kInvalidFile for one it was not given.
static file_t standardStream(n_handle H) { return H >= 0 ? H : kInvalidFile; }
file_t getStdinHandle() { return standardStream(n_input()); }
file_t getStdoutHandle() { return standardStream(n_output()); }
file_t getStderrHandle() { return standardStream(n_log()); }

// The messages of a channel as one run of bytes, which ends when the other
// end has gone.
static Expected<size_t> readMessages(file_t H, HandleState &State,
                                     MutableArrayRef<char> Buf) {
  if (Buf.empty())
    return 0;
  while (State.MessageRead == State.Message.size()) {
    n_result Read = n_channel_receive(H, Buf.data(), Buf.size(),
                                      KABI_CHANNEL_WAIT, nullptr);
    if (Read > 0)
      return Read;
    if (Read == -KABI_ERR_CLOSED)
      return 0;
    if (Read == -KABI_ERR_TOO_LARGE) {
      Read = n_channel_receive(H, nullptr, 0, KABI_CHANNEL_WAIT | KABI_CHANNEL_PEEK,
                               nullptr);
      if (Read >= 0) {
        State.Message.resize(Read);
        Read = n_channel_receive(H, State.Message.data(), Read, KABI_CHANNEL_WAIT,
                                 nullptr);
      }
      if (Read >= 0) {
        State.Message.resize(Read);
        State.MessageRead = 0;
      }
    }
    if (Read < 0)
      return errorCodeToError(nocturne::errorCode(Read));
    // An empty message carries no bytes: the next one is waited for.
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
  if (State->Kind != KABI_KIND_DOCUMENT)
    return readMessages(FD, *State, Buf);
  n_result Read =
      n_document_read_at(FD, State->Position, Buf.data(), Buf.size());
  if (Read < 0)
    return errorCodeToError(nocturne::errorCode(Read));
  State->Position += Read;
  return Read;
}

Expected<size_t> readNativeFileSlice(file_t FD, MutableArrayRef<char> Buf,
                                     uint64_t Offset) {
  sandbox::violationIfEnabled();

  n_result Read = n_document_read_at(FD, Offset, Buf.data(), Buf.size());
  if (Read < 0)
    return errorCodeToError(nocturne::errorCode(Read));
  return Read;
}

// A document's claim is its lock: shared claims stand together, an exclusive
// one alone (n_document_claim).
static std::error_code claim(int FD, LockKind Kind, bool Wait) {
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  n_result R = n_document_claim(
      FD, Kind == LockKind::Shared ? KABI_CLAIM_SHARED : KABI_CLAIM_EXCLUSIVE, Wait);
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
    n_sleep_until(n_clock_after(KABI_NS_PER_MS));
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
  n_result R = n_document_release(FD);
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

  // No links and no "~" (expand_tilde): the real path is the complete one,
  // with each name as its entry keeps it.
  Dest.clear();
  if (Path.isTriviallyEmpty())
    return std::error_code();
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  const size_t Root = 3; // "C:\"
  Dest.append(Full.begin(), Full.begin() + Root);
  for (size_t Start = Root; Start < Full.size();) {
    size_t End = std::min(Full.find('\\', Start), Full.size());
    char After = Full.data()[End]; // '\\', or the nul after Full
    Full.data()[End] = 0;
    kabi_entry Entry;
    n_result R = n_entry_info(Full.data(), &Entry);
    Full.data()[End] = After;
    if (R < 0) {
      Dest.clear();
      return nocturne::errorCode(R);
    }
    if (Dest.size() > Root)
      Dest.push_back('\\');
    Dest.append(Entry.name, Entry.name + std::strlen(Entry.name));
    Start = End + 1;
  }
  return std::error_code();
}

std::error_code readlink(const Twine &Path, SmallVectorImpl<char> &Dest) {
  // No entry is a link.
  Dest.clear();
  return make_error_code(errc::invalid_argument);
}

} // end namespace fs

namespace path {

static void assignFolder(SmallVectorImpl<char> &Result, const char *Folder) {
  Result.assign(Folder, Folder + std::strlen(Folder));
}

bool home_directory(SmallVectorImpl<char> &Result) {
  assignFolder(Result, n_user_folder());
  return true;
}

// What an app keeps goes in the user's AppData, in a folder named for it.
bool user_config_directory(SmallVectorImpl<char> &Result) {
  assignFolder(Result, n_user_folder());
  append(Result, "AppData");
  return true;
}

bool cache_directory(SmallVectorImpl<char> &Result) {
  return user_config_directory(Result);
}

void system_temp_directory(bool ErasedOnReboot, SmallVectorImpl<char> &Result) {
  // The one temporary folder is emptied at every start.
  assignFolder(Result, n_temp_folder());
}

} // end namespace path

} // end namespace sys
} // end namespace llvm
