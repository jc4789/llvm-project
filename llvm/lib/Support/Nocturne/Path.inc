//===- Nocturne/Path.inc - Nocturne Path Implementation ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Path の API を Nocturne の現行 64 bit 型付きストア（core/store.h）・
// 終わりを待つ操作（n_handle_call_wait）・構造化コマンド（core/command.h）の上に実装する。
// ローカル FD（3 以上）は内部で完全な 64 bit n_handle を保持し、0/1/2 は
// コマンド出力チャンネルまたはシステムログへ直結する予約番号とする。
//
//===----------------------------------------------------------------------===//

#include "Nocturne.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/MathExtras.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace llvm {
namespace sys {

namespace {

bool isFullDrivePath(StringRef P) {
  return P.size() >= 3 && ((P[0] | 0x20) >= 'a' && (P[0] | 0x20) <= 'z') &&
         P[1] == ':' && (P[2] == '\\' || P[2] == '/');
}

bool sameStoreName(StringRef A, StringRef B) {
  mbstate_t Sa = {}, Sb = {};
  size_t Ia = 0, Ib = 0;
  while (Ia < A.size() && Ib < B.size()) {
    char32_t Ca = 0, Cb = 0;
    size_t Ra = ::mbrtoc32(&Ca, A.data() + Ia, A.size() - Ia, &Sa);
    size_t Rb = ::mbrtoc32(&Cb, B.data() + Ib, B.size() - Ib, &Sb);
    if (Ra == 0 || Ra > A.size() - Ia || Rb == 0 || Rb > B.size() - Ib)
      return false;
    if (std::towlower(static_cast<wint_t>(Ca)) !=
        std::towlower(static_cast<wint_t>(Cb)))
      return false;
    Ia += Ra;
    Ib += Rb;
  }
  return Ia == A.size() && Ib == B.size();
}

std::string normalizeNocturnePath(StringRef Raw) {
  std::string Norm;
  Norm.reserve(Raw.size());
  for (char C : Raw)
    Norm.push_back(C == '/' ? '\\' : C);

  std::string Prefix;
  size_t Pos = 0;
  if (isFullDrivePath(Norm)) {
    Prefix.assign(Norm.data(), 3);
    Pos = 3;
  } else if (!Norm.empty() && Norm[0] == '\\') {
    Prefix = "\\";
    Pos = 1;
  }

  std::vector<StringRef> Segs;
  while (Pos < Norm.size()) {
    while (Pos < Norm.size() && Norm[Pos] == '\\')
      ++Pos;
    if (Pos >= Norm.size())
      break;
    size_t Start = Pos;
    while (Pos < Norm.size() && Norm[Pos] != '\\')
      ++Pos;
    StringRef Seg(Norm.data() + Start, Pos - Start);
    if (Seg == ".")
      continue;
    if (Seg == "..") {
      if (!Segs.empty() && Segs.back() != "..") {
        Segs.pop_back();
      } else if (Prefix.empty()) {
        Segs.push_back(Seg);
      }
      continue;
    }
    Segs.push_back(Seg);
  }

  std::string Out = Prefix;
  for (size_t I = 0; I < Segs.size(); ++I) {
    if (I > 0)
      Out.push_back('\\');
    Out.append(Segs[I].data(), Segs[I].size());
  }
  return Out;
}

int64_t pathBelow(StringRef Base, StringRef Full) {
  while (Base.size() > 3 && Base.back() == '\\')
    Base = Base.drop_back();
  if (Base.size() == 3 && isFullDrivePath(Base)) {
    if (!isFullDrivePath(Full) || ((Base[0] | 0x20) != (Full[0] | 0x20)))
      return -1;
    return 3;
  }
  size_t I = 0, J = 0;
  for (;;) {
    size_t Bi = I, Pj = J;
    while (I < Base.size() && Base[I] != '\\')
      ++I;
    while (J < Full.size() && Full[J] != '\\')
      ++J;
    if (!sameStoreName(Base.slice(Bi, I), Full.slice(Pj, J)))
      return -1;
    if (I == Base.size()) {
      if (J == Full.size())
        return static_cast<int64_t>(J);
      if (Full[J] == '\\')
        return static_cast<int64_t>(J + 1);
      return -1;
    }
    if (J == Full.size())
      return -1;
    ++I;
    ++J;
  }
}

struct CurrentDirState {
  std::mutex Lock;
  bool Initialized = false;
  std::string Path;
};

CurrentDirState &currentDirState() {
  static CurrentDirState *State = new CurrentDirState();
  return *State;
}

n_handle commandOutChannel() {
  const struct n_startup_frame *Sf = n_process_startup();
  struct n_command_start Start;
  if (!Sf || !Sf->frame ||
      N_FRAME_READ(Sf->frame, Sf->frame_bytes, N_COMMAND_START_SCHEMA,
                   &Start) < 0)
    return 0;
  if (Start.out == 0 || Start.out > Sf->handle_count)
    return 0;
  return Sf->handles[Start.out - 1];
}

n_result getCurrentDirString(std::string &Out) {
  CurrentDirState &St = currentDirState();
  std::lock_guard<std::mutex> Guard(St.Lock);
  if (!St.Initialized) {
    St.Initialized = true;
    const struct n_startup_frame *Sf = n_process_startup();
    struct n_command_start Start;
    if (Sf && Sf->frame &&
        N_FRAME_READ(Sf->frame, Sf->frame_bytes, N_COMMAND_START_SCHEMA,
                     &Start) >= 0) {
      if (n_frame_slice_fits(Sf->frame, Start.cwd_path, 1) &&
          Start.cwd_path.count) {
        n_text T = n_frame_text(Sf->frame, Start.cwd_path);
        St.Path = normalizeNocturnePath(
            StringRef(reinterpret_cast<const char *>(T.utf8_ptr), T.byte_len));
      } else if (Start.cwd && Start.cwd <= Sf->handle_count) {
        std::string P;
        if (nocturne::queryHandlePath(Sf->handles[Start.cwd - 1], P) >= 0)
          St.Path = normalizeNocturnePath(P);
      }
    }
    if (St.Path.empty() && Sf && Sf->program) {
      std::string P;
      if (nocturne::queryHandlePath(Sf->program, P) >= 0)
        St.Path = normalizeNocturnePath(P);
    }
  }
  if (St.Path.empty())
    return -N_ERR_NOT_FOUND;
  Out = St.Path;
  return 0;
}

n_result resolveFullPath(StringRef Raw, std::string &Out) {
  if (Raw.empty())
    return -N_ERR_NOT_FOUND;
  if (isFullDrivePath(Raw)) {
    Out = normalizeNocturnePath(Raw);
    return 0;
  }
  std::string Cwd;
  if (getCurrentDirString(Cwd) < 0) {
    Out = normalizeNocturnePath(Raw);
    return 0;
  }
  std::string Combined = Cwd;
  if (!Combined.empty() && Combined.back() != '\\')
    Combined.push_back('\\');
  Combined.append(Raw.data(), Raw.size());
  Out = normalizeNocturnePath(Combined);
  return 0;
}

n_result resolveToBase(const std::string &Full, n_handle &Base,
                       std::string &Rest) {
  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf)
    return -N_ERR_NOT_FOUND;
  if (!isFullDrivePath(Full)) {
    if (!Sf->program)
      return -N_ERR_NOT_FOUND;
    Base = Sf->program;
    Rest = Full;
    while (!Rest.empty() && Rest.front() == '\\')
      Rest.erase(Rest.begin());
    while (!Rest.empty() && Rest.back() == '\\')
      Rest.pop_back();
    return 0;
  }
  n_handle Fixed[2] = {Sf->program, Sf->system};
  uint64_t Total = 2 + Sf->handle_count;
  size_t BestLen = 0;
  bool Found = false;
  for (uint64_t K = 0; K < Total; ++K) {
    n_handle H = K < 2 ? Fixed[K] : Sf->handles[K - 2];
    if (!H)
      continue;
    std::string HPath;
    if (nocturne::queryHandlePath(H, HPath) < 0 || HPath.empty())
      continue;
    int64_t At = pathBelow(HPath, Full);
    if (At >= 0 && (!Found || HPath.size() > BestLen)) {
      Found = true;
      BestLen = HPath.size();
      Base = H;
      Rest.assign(Full.data() + At, Full.size() - static_cast<size_t>(At));
    }
  }
  if (!Found)
    return -N_ERR_NOT_FOUND;
  while (!Rest.empty() && Rest.back() == '\\')
    Rest.pop_back();
  return 0;
}

n_result listStoreChildren(n_handle H, std::vector<nocturne::StoreEntry> &Out) {
  Out.clear();
  const uint64_t BufBytes = 65536;
  void *Mem = nullptr;
  n_result R = n_alloc(BufBytes, 0, &Mem);
  if (R < 0)
    return R;
  std::string After;
  uint64_t More = 1;
  while (More != 0) {
    struct n_store_list Args = {
        {reinterpret_cast<const uint8_t *>(After.data()), After.size()},
        static_cast<struct n_frame *>(Mem),
        BufBytes};
    R = n_handle_call_wait(H, N_STORE_LIST, &Args, sizeof(Args), &More);
    if (R < 0) {
      n_free(Mem);
      return R;
    }
    uint64_t Count = static_cast<uint64_t>(R);
    if (Count == 0)
      break;
    const auto *Frame = static_cast<const struct n_frame *>(Mem);
    if (!n_frame_fits(Frame, BufBytes) ||
        !n_frame_is(Frame, N_STORE_LIST_SCHEMA) ||
        Frame->payload_bytes < Count * sizeof(struct n_store_child)) {
      n_free(Mem);
      return -N_ERR_CORRUPT;
    }
    const auto *Children =
        static_cast<const struct n_store_child *>(n_frame_payload(Frame));
    for (uint64_t I = 0; I < Count; ++I) {
      if (!n_frame_slice_fits(Frame, Children[I].name, 1) ||
          !n_frame_slice_fits(Frame, Children[I].type, 1)) {
        n_free(Mem);
        return -N_ERR_CORRUPT;
      }
      n_text Nm = n_frame_text(Frame, Children[I].name);
      n_text Ty = n_frame_text(Frame, Children[I].type);
      nocturne::StoreEntry E;
      E.NodeID = Children[I].node_id;
      E.Size = Children[I].size;
      E.Modified = Children[I].modified;
      E.IsFile = (Ty.byte_len == sizeof(N_TYPE_FILE) - 1 &&
                  std::memcmp(Ty.utf8_ptr, N_TYPE_FILE,
                              sizeof(N_TYPE_FILE) - 1) == 0);
      E.Name.assign(reinterpret_cast<const char *>(Nm.utf8_ptr), Nm.byte_len);
      After = E.Name;
      Out.push_back(std::move(E));
    }
  }
  n_free(Mem);
  return 0;
}

// このプロセスに写したイメージのうち、番地 Address を含む物。
n_result imageAt(uint64_t Address, struct n_process_image &Out) {
  struct n_frame *Frame = nullptr;
  uint64_t Bytes = 0;
  n_result R = n_handle_query_all(n_process_startup()->process,
                                  N_TEXT(N_PROCESS_QUERY_IMAGES), &Frame,
                                  &Bytes);
  if (R < 0)
    return R;
  R = -N_ERR_NOT_FOUND;
  if (n_frame_is(Frame, N_PROCESS_IMAGES_SCHEMA)) {
    ArrayRef<struct n_process_image> Images(
        static_cast<const struct n_process_image *>(n_frame_payload(Frame)),
        Frame->payload_bytes / sizeof(struct n_process_image));
    for (const struct n_process_image &Image : Images) {
      if (Address >= Image.base && Address - Image.base < Image.span) {
        Out = Image;
        R = 0;
        break;
      }
    }
  }
  n_free(Frame);
  return R;
}

void splitWallNs(int64_t WallNs, int64_t &Sec, uint32_t &Nsec) {
  Sec = WallNs / 1000000000LL;
  int64_t Rem = WallNs % 1000000000LL;
  if (Rem < 0) {
    --Sec;
    Rem += 1000000000LL;
  }
  Nsec = static_cast<uint32_t>(Rem);
}

// ローカル FD（3 以上）が保持する 64 bit ストアハンドルとカーソル状態。
struct HandleState {
  std::mutex Lock;
  nocturne::OwnedHandle Handle;
  bool IsFile = true;
  bool Append = false;
  bool Rewrite = false;
  uint64_t Position = 0;
};

class HandleStates {
  std::mutex Lock;
  int NextFD = 3;
  DenseMap<int, std::shared_ptr<HandleState>> States;

public:
  int insert(nocturne::OwnedHandle H, bool IsFile, bool Append, bool Rewrite) {
    auto State = std::make_shared<HandleState>();
    State->Handle = std::move(H);
    State->IsFile = IsFile;
    State->Append = Append;
    State->Rewrite = Rewrite;
    std::lock_guard<std::mutex> Guard(Lock);
    int FD = NextFD++;
    if (NextFD < 3)
      NextFD = 3;
    while (States.count(FD)) {
      FD = NextFD++;
      if (NextFD < 3)
        NextFD = 3;
    }
    States[FD] = std::move(State);
    return FD;
  }

  std::shared_ptr<HandleState> get(int FD) {
    std::lock_guard<std::mutex> Guard(Lock);
    auto I = States.find(FD);
    return I == States.end() ? nullptr : I->second;
  }

  std::shared_ptr<HandleState> take(int FD) {
    std::lock_guard<std::mutex> Guard(Lock);
    auto I = States.find(FD);
    if (I == States.end())
      return nullptr;
    auto S = std::move(I->second);
    States.erase(I);
    return S;
  }
};

HandleStates &handleStates() {
  static HandleStates *States = new HandleStates();
  return *States;
}

std::error_code writeCommandOrLog(bool IsErr, StringRef Data) {
  if (Data.empty())
    return std::error_code();
  if (n_handle Out = commandOutChannel()) {
    struct n_frame_build B = {};
    uint64_t Extra = (Data.size() + 7) & ~uint64_t(7);
    auto *Msg = static_cast<struct n_command_text *>(
        n_frame_build_begin(&B, sizeof(struct n_command_text), Extra));
    if (Msg) {
      Msg->flags = N_COMMAND_TEXT_NO_NEWLINE |
                   (IsErr ? N_COMMAND_TEXT_ERROR : 0);
      Msg->text = n_frame_build_text(&B, nocturne::textOf(Data));
      struct n_frame *Frame = nullptr;
      uint64_t Bytes = 0;
      if (n_frame_build_end(&B, N_COMMAND_TEXT_SCHEMA, nullptr, 0, &Frame,
                            &Bytes) >= 0) {
        n_result R = n_channel_send_wait(Out, Frame, Bytes, N_CLOCK_NEVER);
        n_free(Frame);
        if (R < 0)
          return nocturne::errorCode(R);
        return std::error_code();
      }
    }
  }
  (void)n_log(nocturne::textOf(Data));
  return std::error_code();
}

} // end anonymous namespace

std::error_code nocturne::completePath(const Twine &Path,
                                       SmallVectorImpl<char> &Result) {
  SmallString<128> Storage;
  StringRef Name = Path.toStringRef(Storage);
  std::string Copy;
  if (Name.data() >= Result.data() &&
      Name.data() < Result.data() + Result.size()) {
    Copy = Name.str();
    Name = Copy;
  }
  std::string Full;
  n_result R = resolveFullPath(Name, Full);
  if (R < 0) {
    Result.clear();
    return errorCode(R);
  }
  Result.assign(Full.begin(), Full.end());
  return std::error_code();
}

n_result nocturne::openStorePath(StringRef Path, uint64_t Access,
                                 OwnedHandle &Out) {
  std::string Full;
  n_result R = resolveFullPath(Path, Full);
  if (R < 0)
    return R;
  n_handle Base = 0;
  std::string Rest;
  R = resolveToBase(Full, Base, Rest);
  if (R < 0)
    return R;
  if (Rest.empty()) {
    Out.reset(Base, false);
    return 0;
  }
  n_handle H = 0;
  R = n_handle_open(Base, textOf(Rest), Access | N_ACCESS_QUERY, nullptr, &H);
  if (R < 0)
    return R;
  Out.reset(H, true);
  return 0;
}

n_result nocturne::openStoreParent(StringRef Path, uint64_t ParentAccess,
                                   OwnedHandle &Parent, std::string &Leaf) {
  std::string Full;
  n_result R = resolveFullPath(Path, Full);
  if (R < 0)
    return R;
  n_handle Base = 0;
  std::string Rest;
  R = resolveToBase(Full, Base, Rest);
  if (R < 0)
    return R;
  if (Rest.empty())
    return -N_ERR_INVALID;
  size_t Sep = Rest.rfind('\\');
  if (Sep == std::string::npos) {
    Parent.reset(Base, false);
    Leaf = std::move(Rest);
    return 0;
  }
  n_handle H = 0;
  R = n_handle_open(Base, textOf(StringRef(Rest).substr(0, Sep)),
                    ParentAccess | N_ACCESS_QUERY, nullptr, &H);
  if (R < 0)
    return R;
  Parent.reset(H, true);
  Leaf.assign(Rest.data() + Sep + 1, Rest.size() - Sep - 1);
  return 0;
}

n_result nocturne::openStoreChild(n_handle Parent, StringRef Name,
                                  uint64_t Access, uint64_t OpenFlags,
                                  StringRef TypeName, OwnedHandle &Out) {
  struct n_frame_build B = {};
  uint64_t Extra = (TypeName.size() + 7) & ~uint64_t(7);
  auto *Open = static_cast<struct n_store_open *>(
      n_frame_build_begin(&B, sizeof(struct n_store_open), Extra));
  if (!Open)
    return -N_ERR_NO_MEMORY;
  Open->flags = OpenFlags;
  Open->type = n_frame_build_text(&B, textOf(TypeName));
  Open->lifetime = 0;
  Open->id = 0;

  struct n_frame *Params = nullptr;
  uint64_t ParamsBytes = 0;
  n_result R = n_frame_build_end(&B, N_STORE_OPEN_SCHEMA, nullptr, 0, &Params,
                                 &ParamsBytes);
  if (R < 0)
    return R;
  struct n_frames Frames = {Params, ParamsBytes, nullptr, 0};
  n_handle H = 0;
  R = n_handle_open(Parent, textOf(Name), Access | N_ACCESS_QUERY, &Frames, &H);
  n_free(Params);
  if (R < 0)
    return R;
  Out.reset(H, true);
  return 0;
}

std::error_code nocturne::saveFile(StringRef Path, const void *Data,
                                   size_t Bytes) {
  OwnedHandle Parent;
  std::string Leaf;
  n_result R = openStoreParent(
      Path, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE, Parent, Leaf);
  if (R < 0)
    return errorCode(R);

  OwnedHandle Target;
  bool IsRewrite = false;
  R = openStoreChild(Parent.H, Leaf, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE,
                     N_STORE_OPEN_CREATE | N_STORE_OPEN_NEW, N_TYPE_FILE,
                     Target);
  if (R == -N_ERR_EXISTS) {
    OwnedHandle Existing;
    R = openStoreChild(Parent.H, Leaf, N_STORE_ACCESS_WRITE, 0, N_TYPE_FILE,
                       Existing);
    if (R < 0)
      return errorCode(R);
    n_result Rw = n_handle_call(Existing.H, N_STORE_REWRITE, nullptr, 0);
    if (Rw < 0)
      return errorCode(Rw);
    Target.reset(static_cast<n_handle>(Rw), true);
    IsRewrite = true;
  } else if (R < 0) {
    return errorCode(R);
  }

  const auto *Ptr = static_cast<const uint8_t *>(Data);
  size_t Done = 0;
  while (Done < Bytes) {
    R = storeWrite(Target.H, Done, Ptr + Done, Bytes - Done);
    if (R < 0)
      return errorCode(R);
    Done += (R > 0) ? static_cast<size_t>(R) : (Bytes - Done);
  }
  R = n_store_commit(Target.H);
  (void)IsRewrite;
  return R < 0 ? errorCode(R) : std::error_code();
}

std::error_code nocturne::write(fs::file_t H, StringRef Data) {
  if (H == 1 || H == 2)
    return writeCommandOrLog(H == 2, Data);
  if (H == 0)
    return make_error_code(errc::bad_file_descriptor);
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (!State->IsFile)
    return make_error_code(errc::invalid_argument);

  while (!Data.empty()) {
    n_result R = 0;
    if (State->Append) {
      R = n_file_append(State->Handle.H, Data.data(), Data.size());
      if (R < 0)
        return errorCode(R);
      Data = StringRef();
    } else {
      R = storeWrite(State->Handle.H, State->Position, Data.data(),
                     Data.size());
      if (R < 0)
        return errorCode(R);
      size_t Written = (R > 0) ? static_cast<size_t>(R) : Data.size();
      State->Position += Written;
      Data = Data.drop_front(Written);
    }
  }
  return std::error_code();
}

int64_t nocturne::position(fs::file_t H) {
  if (H <= 2)
    return -1;
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return -1;
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (!State->IsFile || State->Append)
    return -1;
  return static_cast<int64_t>(State->Position);
}

std::error_code nocturne::setPosition(fs::file_t H, uint64_t Position) {
  if (H <= 2)
    return make_error_code(errc::invalid_seek);
  std::shared_ptr<HandleState> State = handleStates().get(H);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (!State->IsFile || State->Append)
    return make_error_code(errc::invalid_seek);
  State->Position = Position;
  return std::error_code();
}

std::error_code nocturne::close(fs::file_t H) {
  if (H < 0 || H <= 2)
    return std::error_code();
  std::shared_ptr<HandleState> State = handleStates().take(H);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (State->Rewrite && State->Handle.H)
    (void)n_store_commit(State->Handle.H);
  n_result R = State->Handle.close();
  return R < 0 ? errorCode(R) : std::error_code();
}

namespace fs {

const file_t kInvalidFile = -1;

// プログラムはノードで、そのイメージは、ノードが直に持つファイルの一つである。どのファイルかは、MainAddr（無ければこの関数）の番地を
// 含むイメージが、どのファイルを写した物かで決まる。起動した者の言う名前（Argv0）は使わない。
std::string getMainExecutable(const char *Argv0, void *MainAddr) {
  (void)Argv0;
  const n_handle Program = n_process_startup()->program;
  const uint64_t Address = MainAddr
                               ? reinterpret_cast<uint64_t>(MainAddr)
                               : reinterpret_cast<uint64_t>(&getMainExecutable);
  struct n_process_image Image;
  nocturne::StoreEntry Node;
  std::string Path;
  std::vector<nocturne::StoreEntry> Files;
  if (imageAt(Address, Image) < 0 ||
      nocturne::queryHandleInfo(Program, Node) < 0 ||
      Node.VolumeID != Image.volume_id ||
      nocturne::queryHandlePath(Program, Path) < 0 || Path.empty() ||
      listStoreChildren(Program, Files) < 0)
    return std::string();
  for (const nocturne::StoreEntry &File : Files) {
    if (File.NodeID == Image.node_id)
      return Path + '\\' + File.Name;
  }
  return std::string();
}

TimePoint<> basic_file_status::getLastAccessedTime() const {
  return getLastModificationTime();
}

TimePoint<> basic_file_status::getLastModificationTime() const {
  return toTimePoint(ModifiedSeconds, ModifiedNanoseconds);
}

UniqueID file_status::getUniqueID() const { return UniqueID(VolumeID, EntryID); }

uint32_t file_status::getLinkCount() const { return 1; }

ErrorOr<space_info> disk_space(const Twine &Path) {
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  nocturne::OwnedHandle H;
  n_result R = nocturne::openStorePath(Full, N_STORE_ACCESS_READ, H);
  if (R < 0)
    return nocturne::errorCode(R);
  struct n_store_volume Vol = {};
  R = nocturne::queryHandleVolume(H.H, Vol);
  if (R < 0)
    return nocturne::errorCode(R);
  space_info Space;
  Space.capacity = Vol.total;
  Space.free = Vol.total >= Vol.used ? Vol.total - Vol.used : 0;
  Space.available = Vol.available;
  return Space;
}

std::error_code current_path(SmallVectorImpl<char> &Result) {
  sandbox::violationIfEnabled();
  std::string Dir;
  n_result R = getCurrentDirString(Dir);
  if (R < 0)
    return nocturne::errorCode(R);
  Result.assign(Dir.begin(), Dir.end());
  return std::error_code();
}

std::error_code set_current_path(const Twine &Path) {
  sandbox::violationIfEnabled();
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  nocturne::OwnedHandle H;
  n_result R = nocturne::openStorePath(Full, N_STORE_ACCESS_READ, H);
  if (R < 0)
    return nocturne::errorCode(R);
  nocturne::StoreEntry Info;
  R = nocturne::queryHandleInfo(H.H, Info);
  if (R < 0)
    return nocturne::errorCode(R);
  if (Info.IsFile)
    return make_error_code(errc::not_a_directory);
  CurrentDirState &St = currentDirState();
  std::lock_guard<std::mutex> Guard(St.Lock);
  St.Initialized = true;
  St.Path.assign(Full.data(), Full.size());
  return std::error_code();
}

std::error_code create_directory(const Twine &Path, bool IgnoreExisting,
                                 perms Perms) {
  (void)Perms;
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  nocturne::OwnedHandle Parent;
  std::string Leaf;
  n_result R = nocturne::openStoreParent(
      Full, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE, Parent, Leaf);
  if (R < 0)
    return nocturne::errorCode(R);
  nocturne::OwnedHandle Child;
  R = nocturne::openStoreChild(Parent.H, Leaf, N_STORE_ACCESS_READ,
                               N_STORE_OPEN_CREATE | N_STORE_OPEN_NEW,
                               "node_general", Child);
  if (R < 0 && !(R == -N_ERR_EXISTS && IgnoreExisting))
    return nocturne::errorCode(R);
  return std::error_code();
}

std::error_code create_symlink(const Twine &To, const Twine &From) {
  (void)To;
  (void)From;
  return make_error_code(errc::function_not_supported);
}

std::error_code create_link(const Twine &To, const Twine &From) {
  (void)To;
  (void)From;
  return make_error_code(errc::function_not_supported);
}

std::error_code create_hard_link(const Twine &To, const Twine &From) {
  (void)To;
  (void)From;
  return make_error_code(errc::function_not_supported);
}

std::error_code remove(const Twine &Path, bool IgnoreNonExisting) {
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  nocturne::OwnedHandle Parent;
  std::string Leaf;
  n_result R = nocturne::openStoreParent(
      Full, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE, Parent, Leaf);
  if (R < 0) {
    if (R == -N_ERR_NOT_FOUND && IgnoreNonExisting)
      return std::error_code();
    return nocturne::errorCode(R);
  }
  struct n_store_name Nm = {nocturne::textOf(Leaf)};
  R = n_handle_call(Parent.H, N_STORE_REMOVE, &Nm, sizeof Nm);
  if (R < 0 && !(R == -N_ERR_NOT_FOUND && IgnoreNonExisting))
    return nocturne::errorCode(R);
  return std::error_code();
}

std::error_code is_local(const Twine &Path, bool &Result) {
  (void)Path;
  sandbox::violationIfEnabled();
  Result = true;
  return std::error_code();
}

std::error_code is_local(int FD, bool &Result) {
  (void)FD;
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
  nocturne::OwnedHandle FromParent, ToParent;
  std::string FromLeaf, ToLeaf;
  n_result R = nocturne::openStoreParent(
      FullFrom, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE, FromParent,
      FromLeaf);
  if (R < 0)
    return nocturne::errorCode(R);
  R = nocturne::openStoreParent(
      FullTo, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE, ToParent, ToLeaf);
  if (R < 0)
    return nocturne::errorCode(R);
  struct n_store_move Mv = {};
  Mv.name = nocturne::textOf(FromLeaf);
  Mv.to = ToParent.H;
  Mv.to_name = nocturne::textOf(ToLeaf);
  R = n_handle_call(FromParent.H, N_STORE_REPLACE, &Mv, sizeof Mv);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code resize_file(int FD, uint64_t Size) {
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  std::lock_guard<std::mutex> Guard(State->Lock);
  n_result R = n_file_set_size(State->Handle.H, Size);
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
  nocturne::OwnedHandle H;
  n_result R = nocturne::openStorePath(Full, N_STORE_ACCESS_READ, H);
  if (R < 0)
    return nocturne::errorCode(R);
  nocturne::StoreEntry Info;
  R = nocturne::queryHandleInfo(H.H, Info);
  if (R < 0)
    return nocturne::errorCode(R);
  if (Mode == AccessMode::Execute && !Info.IsFile)
    return make_error_code(errc::permission_denied);
  return std::error_code();
}

bool can_execute(const Twine &Path) {
  sandbox::violationIfEnabled();
  return !access(Path, AccessMode::Execute);
}

bool equivalent(file_status A, file_status B) {
  assert(status_known(A) && status_known(B));
  return A.EntryID && A.VolumeID == B.VolumeID && A.EntryID == B.EntryID;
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
  Dest.clear();
  Path.toVector(Dest);
}

static std::error_code fillStatus(n_result R, const nocturne::StoreEntry &Info,
                                  file_status &Result) {
  if (R < 0) {
    std::error_code EC = nocturne::errorCode(R);
    Result = file_status(EC == errc::no_such_file_or_directory
                             ? file_type::file_not_found
                             : file_type::status_error);
    return EC;
  }
  int64_t Sec = 0;
  uint32_t Nsec = 0;
  splitWallNs(Info.Modified, Sec, Nsec);
  file_type Type =
      Info.IsFile ? file_type::regular_file : file_type::directory_file;
  Result = file_status(Type, all_all, Info.VolumeID, Info.NodeID, Sec, Nsec,
                       Info.Size);
  return std::error_code();
}

std::error_code status(const Twine &Path, file_status &Result, bool Follow) {
  (void)Follow;
  sandbox::violationIfEnabled();
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full)) {
    Result = file_status(file_type::status_error);
    return EC;
  }
  nocturne::OwnedHandle H;
  n_result R = nocturne::openStorePath(Full, N_STORE_ACCESS_READ, H);
  nocturne::StoreEntry Info;
  if (R >= 0)
    R = nocturne::queryHandleInfo(H.H, Info);
  return fillStatus(R, Info, Result);
}

std::error_code status(int FD, file_status &Result) {
  sandbox::violationIfEnabled();
  if (FD == 0 || FD == 1 || FD == 2) {
    Result = file_status(file_type::fifo_file, all_all, 0, 0, 0, 0, 0);
    return std::error_code();
  }
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State) {
    Result = file_status(file_type::status_error);
    return make_error_code(errc::bad_file_descriptor);
  }
  nocturne::StoreEntry Info;
  n_result R = nocturne::queryHandleInfo(State->Handle.H, Info);
  return fillStatus(R, Info, Result);
}

unsigned getUmask() { return 0; }

std::error_code setPermissions(const Twine &Path, perms Permissions) {
  (void)Path;
  (void)Permissions;
  return std::error_code();
}

std::error_code setPermissions(int FD, perms Permissions) {
  (void)FD;
  (void)Permissions;
  return std::error_code();
}

std::error_code
setLastAccessAndModificationTime(int FD, TimePoint<> AccessTime,
                                 TimePoint<> ModificationTime) {
  (void)AccessTime;
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  int64_t WallNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                       ModificationTime.time_since_epoch())
                       .count();
  n_result R = n_handle_call(State->Handle.H, N_STORE_SET_MODIFIED, &WallNs,
                             sizeof WallNs);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code mapped_file_region::init(int FD, uint64_t Offset, mapmode Mode,
                                         const char *Name) {
  (void)Name;
  assert(Size != 0);
  if (Mode == readwrite)
    return make_error_code(errc::function_not_supported);
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  size_t Bytes = alignTo(Size, alignment());
  void *Memory = nullptr;
  n_result R = n_memory_reserve(0, Bytes, 0, 0, N_MEMORY_READ | N_MEMORY_WRITE,
                                0, &Memory);
  if (R < 0)
    return nocturne::errorCode(R);
  for (size_t Done = 0; Done < Size;) {
    R = nocturne::storeRead(State->Handle.H, Offset + Done,
                            static_cast<uint8_t *>(Memory) + Done, Size - Done);
    if (R <= 0)
      break;
    Done += static_cast<size_t>(R);
  }
  if (R >= 0 && Mode == readonly)
    R = n_memory_protect(0, Memory, Bytes, N_MEMORY_READ);
  if (R < 0) {
    n_memory_release(0, Memory, Bytes);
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
    n_memory_release(0, Mapping, alignTo(Size, alignment()));
}

std::error_code mapped_file_region::sync() const { return std::error_code(); }
void mapped_file_region::dontNeedImpl() {}
void mapped_file_region::willNeedImpl() {}
void mapped_file_region::randomAccessImpl() {}
int mapped_file_region::alignment() { return Process::getPageSizeEstimate(); }

namespace {

struct FolderListing {
  std::vector<nocturne::StoreEntry> Entries;
  size_t Next = 0;
};

} // end anonymous namespace

std::error_code detail::directory_iterator_construct(detail::DirIterState &It,
                                                     StringRef Path,
                                                     bool FollowSymlinks) {
  sandbox::violationIfEnabled();
  SmallString<256> Folder;
  if (std::error_code EC = nocturne::completePath(Path, Folder))
    return EC;
  nocturne::OwnedHandle H;
  n_result R = nocturne::openStorePath(Folder, N_STORE_ACCESS_READ, H);
  if (R < 0)
    return nocturne::errorCode(R);
  auto Listing = std::make_unique<FolderListing>();
  if ((R = listStoreChildren(H.H, Listing->Entries)) < 0)
    return nocturne::errorCode(R);

  It.IterationHandle = reinterpret_cast<intptr_t>(Listing.release());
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
  const nocturne::StoreEntry &Entry = Listing.Entries[Listing.Next++];
  int64_t Sec = 0;
  uint32_t Nsec = 0;
  splitWallNs(Entry.Modified, Sec, Nsec);
  file_type Type =
      Entry.IsFile ? file_type::regular_file : file_type::directory_file;
  It.CurrentEntry.replace_filename(
      Entry.Name, Type,
      basic_file_status(Type, all_all, Sec, Nsec, Entry.Size));
  return std::error_code();
}

ErrorOr<basic_file_status> directory_entry::status() const { return Status; }

std::error_code openFile(const Twine &Name, int &ResultFD,
                         CreationDisposition Disp, FileAccess Access,
                         OpenFlags Flags, unsigned Mode) {
  (void)Mode;
  sandbox::violationIfEnabled();
  ResultFD = kInvalidFile;
  SmallString<256> Path;
  if (std::error_code EC = nocturne::completePath(Name, Path))
    return EC;
  if (Flags & OF_Append)
    Disp = CD_OpenAlways;

  uint64_t AccessMask = N_STORE_ACCESS_READ;
  if (Access & FA_Write)
    AccessMask |= N_STORE_ACCESS_WRITE;

  nocturne::OwnedHandle FileH;
  bool IsRewrite = false;
  n_result R = -N_ERR_INVALID;

  if (Disp == CD_OpenExisting) {
    R = nocturne::openStorePath(Path, AccessMask, FileH);
  } else {
    nocturne::OwnedHandle Parent;
    std::string Leaf;
    R = nocturne::openStoreParent(
        Path, N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE, Parent, Leaf);
    if (R >= 0) {
      switch (Disp) {
      case CD_CreateNew:
        R = nocturne::openStoreChild(Parent.H, Leaf, AccessMask,
                                     N_STORE_OPEN_CREATE | N_STORE_OPEN_NEW,
                                     N_TYPE_FILE, FileH);
        break;
      case CD_CreateAlways:
        R = nocturne::openStoreChild(Parent.H, Leaf, AccessMask,
                                     N_STORE_OPEN_CREATE | N_STORE_OPEN_NEW,
                                     N_TYPE_FILE, FileH);
        if (R == -N_ERR_EXISTS) {
          nocturne::OwnedHandle Existing;
          R = nocturne::openStoreChild(Parent.H, Leaf, AccessMask, 0,
                                       N_TYPE_FILE, Existing);
          if (R >= 0) {
            if (!(Access & FA_Read)) {
              n_result Rw =
                  n_handle_call(Existing.H, N_STORE_REWRITE, nullptr, 0);
              if (Rw >= 0) {
                FileH.reset(static_cast<n_handle>(Rw), true);
                IsRewrite = true;
              } else {
                R = Rw;
              }
            } else {
              R = n_file_set_size(Existing.H, 0);
              if (R >= 0)
                FileH = std::move(Existing);
            }
          }
        }
        break;
      case CD_OpenAlways:
        R = nocturne::openStoreChild(Parent.H, Leaf, AccessMask,
                                     N_STORE_OPEN_CREATE, N_TYPE_FILE, FileH);
        break;
      case CD_OpenExisting:
        break;
      }
    }
  }
  if (R < 0)
    return nocturne::errorCode(R);

  nocturne::StoreEntry Info;
  bool IsFile = true;
  if (nocturne::queryHandleInfo(FileH.H, Info) >= 0)
    IsFile = Info.IsFile;
  ResultFD =
      handleStates().insert(std::move(FileH), IsFile, Flags & OF_Append,
                            IsRewrite);
  return std::error_code();
}

Expected<int> openNativeFile(const Twine &Name, CreationDisposition Disp,
                             FileAccess Access, OpenFlags Flags,
                             unsigned Mode) {
  sandbox::violationIfEnabled();
  int FD = kInvalidFile;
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
  if (RealPath)
    (void)real_path(Name, *RealPath);
  return std::error_code();
}

Expected<file_t> openNativeFileForRead(const Twine &Name, OpenFlags Flags,
                                       SmallVectorImpl<char> *RealPath) {
  sandbox::violationIfEnabled();
  file_t ResultFD = kInvalidFile;
  std::error_code EC = openFileForRead(Name, ResultFD, Flags, RealPath);
  if (EC)
    return errorCodeToError(EC);
  return ResultFD;
}

file_t getStdinHandle() { return 0; }
file_t getStdoutHandle() { return 1; }
file_t getStderrHandle() { return 2; }

Expected<size_t> readNativeFile(file_t FD, MutableArrayRef<char> Buf) {
  sandbox::violationIfEnabled();
  if (FD == 0)
    return 0;
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return errorCodeToError(make_error_code(errc::bad_file_descriptor));
  std::lock_guard<std::mutex> Guard(State->Lock);
  if (!State->IsFile)
    return errorCodeToError(make_error_code(errc::is_a_directory));
  n_result Read = nocturne::storeRead(State->Handle.H, State->Position,
                                      Buf.data(), Buf.size());
  if (Read < 0)
    return errorCodeToError(nocturne::errorCode(Read));
  State->Position += static_cast<uint64_t>(Read);
  return static_cast<size_t>(Read);
}

Expected<size_t> readNativeFileSlice(file_t FD, MutableArrayRef<char> Buf,
                                     uint64_t Offset) {
  sandbox::violationIfEnabled();
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return errorCodeToError(make_error_code(errc::bad_file_descriptor));
  n_result Read =
      nocturne::storeRead(State->Handle.H, Offset, Buf.data(), Buf.size());
  if (Read < 0)
    return errorCodeToError(nocturne::errorCode(Read));
  return static_cast<size_t>(Read);
}

static std::error_code claim(int FD, LockKind Kind, bool Wait) {
  std::shared_ptr<HandleState> State = handleStates().get(FD);
  if (!State)
    return make_error_code(errc::bad_file_descriptor);
  struct n_store_lock Args = {0, N_STORE_WHOLE,
                              Kind == LockKind::Shared ? 1u : 0u, Wait ? 1u : 0u};
  n_result R = n_handle_call_wait(State->Handle.H, N_STORE_LOCK, &Args,
                                  sizeof(Args), nullptr);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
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
  struct n_store_unlock Args = {0, N_STORE_WHOLE};
  n_result R = n_handle_call_wait(State->Handle.H, N_STORE_UNLOCK, &Args,
                                  sizeof(Args), nullptr);
  return R < 0 ? nocturne::errorCode(R) : std::error_code();
}

std::error_code closeFile(file_t &F) {
  sandbox::violationIfEnabled();
  file_t TmpF = F;
  F = kInvalidFile;
  return nocturne::close(TmpF);
}

std::error_code remove_directories(const Twine &Path, bool IgnoreErrors) {
  // Nocturne の N_STORE_REMOVE はノード配下を再帰的に削除する。
  std::error_code EC = fs::remove(Path, true);
  return IgnoreErrors ? std::error_code() : EC;
}

std::error_code real_path(const Twine &Path, SmallVectorImpl<char> &Dest,
                          bool ExpandTilde) {
  (void)ExpandTilde;
  sandbox::violationIfEnabled();
  Dest.clear();
  if (Path.isTriviallyEmpty())
    return std::error_code();
  SmallString<256> Full;
  if (std::error_code EC = nocturne::completePath(Path, Full))
    return EC;
  nocturne::OwnedHandle H;
  n_result R = nocturne::openStorePath(Full, N_STORE_ACCESS_READ, H);
  if (R < 0)
    return nocturne::errorCode(R);
  std::string Canonical;
  R = nocturne::queryHandlePath(H.H, Canonical);
  if (R < 0)
    return nocturne::errorCode(R);
  Dest.assign(Canonical.begin(), Canonical.end());
  return std::error_code();
}

std::error_code readlink(const Twine &Path, SmallVectorImpl<char> &Dest) {
  (void)Path;
  Dest.clear();
  return make_error_code(errc::invalid_argument);
}

} // end namespace fs

namespace path {

// プログラムのノードの下の、型 Type の子 Subfolder（無ければ作る）。Subfolder が空ならプログラムのノード。
static bool programSubfolder(SmallVectorImpl<char> &Result, StringRef Subfolder,
                             StringRef Type) {
  const struct n_startup_frame *Sf = n_process_startup();
  if (!Sf || !Sf->program)
    return false;
  std::string Base;
  if (nocturne::queryHandlePath(Sf->program, Base) < 0 || Base.empty())
    return false;
  if (!Subfolder.empty()) {
    nocturne::OwnedHandle H;
    if (nocturne::openStoreChild(Sf->program, Subfolder,
                                 N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE,
                                 N_STORE_OPEN_CREATE, Type, H) < 0)
      return false;
  }
  Result.assign(Base.begin(), Base.end());
  if (!Subfolder.empty())
    append(Result, Subfolder);
  return true;
}

bool home_directory(SmallVectorImpl<char> &Result) {
  return programSubfolder(Result, "", "");
}

bool user_config_directory(SmallVectorImpl<char> &Result) {
  return programSubfolder(Result, "programdata", "node_data");
}

bool cache_directory(SmallVectorImpl<char> &Result) {
  return programSubfolder(Result, "cache", "node_cache");
}

void system_temp_directory(bool ErasedOnReboot, SmallVectorImpl<char> &Result) {
  (void)ErasedOnReboot;
  (void)programSubfolder(Result, "tmp", "node_temp");
}

} // end namespace path

} // end namespace sys
} // end namespace llvm
