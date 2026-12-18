#pragma once

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.


/**
 * @file thread_adapters.h
 * @brief Consolidated thread system adapters for monitoring_system
 *
 * Provides thread_to_monitoring_adapter and the thread_system_adapter alias.
 * Include this header to get all thread system adapter functionality.
 */

#include "thread_to_monitoring_adapter.h"

namespace kcenon { namespace monitoring {

// Backward-compatible alias
using thread_system_adapter = thread_to_monitoring_adapter;

} } // namespace kcenon::monitoring
