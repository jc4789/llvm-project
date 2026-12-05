//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

/* Nocturne ネイティブ C++ ABI（docs/nocturne-cxx-abi.md §8）が定める
   標準ライブラリーの型の大きさと揃えを固定する static_assert。 */

#include <__config>

#if defined(__nocturne__)

#  include <array>
#  include <atomic>
#  include <chrono>
#  include <condition_variable>
#  include <cstdint>
#  include <exception>
#  include <filesystem>
#  include <functional>
#  include <memory>
#  include <mutex>
#  include <new>
#  include <optional>
#  include <span>
#  include <string>
#  include <string_view>
#  include <thread>
#  include <tuple>
#  include <typeinfo>
#  include <utility>
#  include <variant>
#  include <vector>

static_assert(std::hardware_destructive_interference_size == 128);
static_assert(std::hardware_constructive_interference_size == 64);

static_assert(sizeof(std::basic_string<char>) == 24 && alignof(std::basic_string<char>) == 8);
static_assert(sizeof(std::basic_string<char16_t>) == 24 && alignof(std::basic_string<char16_t>) == 8);
static_assert(sizeof(std::basic_string<char32_t>) == 24 && alignof(std::basic_string<char32_t>) == 8);
static_assert(sizeof(std::basic_string<wchar_t>) == 24 && alignof(std::basic_string<wchar_t>) == 8);

static_assert(sizeof(std::basic_string_view<char>) == 16 && alignof(std::basic_string_view<char>) == 8);
static_assert(sizeof(std::basic_string_view<wchar_t>) == 16 && alignof(std::basic_string_view<wchar_t>) == 8);

static_assert(sizeof(std::span<int>) == 16 && alignof(std::span<int>) == 8);
static_assert(sizeof(std::span<int, 4>) == 8 && alignof(std::span<int, 4>) == 8);

static_assert(sizeof(std::vector<int>) == 24 && alignof(std::vector<int>) == 8);
static_assert(sizeof(std::vector<bool>) == 24 && alignof(std::vector<bool>) == 8);

static_assert(sizeof(std::unique_ptr<int>) == 8 && alignof(std::unique_ptr<int>) == 8);
static_assert(sizeof(std::shared_ptr<int>) == 16 && alignof(std::shared_ptr<int>) == 8);
static_assert(sizeof(std::weak_ptr<int>) == 16 && alignof(std::weak_ptr<int>) == 8);

static_assert(sizeof(std::function<void()>) == 32 && alignof(std::function<void()>) == 8);

static_assert(sizeof(std::optional<int>) == 16 && alignof(std::optional<int>) == 8);
static_assert(sizeof(std::optional<char>) == 2 && alignof(std::optional<char>) == 1);

static_assert(sizeof(std::variant<char>) == 16 && alignof(std::variant<char>) == 8);
static_assert(sizeof(std::variant<int, double>) == 16 && alignof(std::variant<int, double>) == 8);

static_assert(sizeof(std::exception_ptr) == 8 && alignof(std::exception_ptr) == 8);
static_assert(sizeof(std::type_info) == 32 && alignof(std::type_info) == 8);

static_assert(sizeof(std::atomic<uint64_t>) == 8 && alignof(std::atomic<uint64_t>) == 8);
static_assert(sizeof(std::mutex) == 32 && alignof(std::mutex) == 8);
static_assert(sizeof(std::condition_variable) == 16 && alignof(std::condition_variable) == 8);
static_assert(sizeof(std::once_flag) == 8 && alignof(std::once_flag) == 8);
static_assert(sizeof(std::thread) == 8 && alignof(std::thread) == 8);
static_assert(sizeof(std::chrono::nanoseconds) == 8 && alignof(std::chrono::nanoseconds) == 8);

// std::filesystem にインライン名前空間 __fs が挟まらないことを確認する。
static_assert(sizeof(std::filesystem::path) == sizeof(std::string));

#endif // defined(__nocturne__)
