// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file thread_context.cpp
 * @brief Thread context implementation
 */

#include <kcenon/monitoring/context/thread_context.h>
#include <array>
#include <cstdint>
#include <random>

namespace kcenon { namespace monitoring {

namespace {

std::mt19937_64& thread_local_rng() {
    static thread_local std::mt19937_64 gen([]() {
        std::random_device rd;
        std::seed_seq seq{rd(), rd(), rd(), rd()};
        return std::mt19937_64(seq);
    }());
    return gen;
}

void format_hex_u64(std::uint64_t val, char* out) noexcept {
    static constexpr char kHex[] = "0123456789abcdef";
    for (int i = 15; i >= 0; --i) {
        out[i] = kHex[val & 0xFULL];
        val >>= 4;
    }
}

}  // namespace

// New thread_context implementation
thread_local std::unique_ptr<thread_context_data> thread_context::current_context_;

thread_context_data& thread_context::create(const std::string& request_id) {
    if (request_id.empty()) {
        current_context_ = std::make_unique<thread_context_data>(generate_request_id());
    } else {
        current_context_ = std::make_unique<thread_context_data>(request_id);
    }
    return *current_context_;
}

thread_context_data* thread_context::current() {
    return current_context_.get();
}

bool thread_context::has_context() {
    return current_context_ != nullptr;
}

void thread_context::clear() {
    current_context_.reset();
}

bool thread_context::copy_from(const thread_context_data& source) {
    current_context_ = std::make_unique<thread_context_data>(source);
    return true;
}


std::string thread_context::generate_request_id() {
    // W3C span_id requires 16 lowercase hex characters
    std::array<char, 16> buf{};
    format_hex_u64(thread_local_rng()(), buf.data());
    return std::string(buf.data(), buf.size());
}

std::string thread_context::generate_correlation_id() {
    // W3C trace_id requires 32 lowercase hex characters (no dashes)
    auto& rng = thread_local_rng();
    std::array<char, 32> buf{};
    format_hex_u64(rng(), buf.data());
    format_hex_u64(rng(), buf.data() + 16);
    return std::string(buf.data(), buf.size());
}

} } // namespace kcenon::monitoring