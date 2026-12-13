#!/usr/bin/env bash
set -euo pipefail

# Continuous soak driver for monitoring_system.
# Repeatedly executes high-cardinality resilience, metric storage, and
# thread-safety tests until SIGTERM/SIGINT is received from soak_harness.py.

BUILD_DIR="${1:-build-soak}"
TESTS_BIN="${BUILD_DIR}/bin/monitoring_system_tests"
THREAD_BIN="${BUILD_DIR}/bin/monitoring_thread_safety_test"

if [[ ! -x "${TESTS_BIN}" ]]; then
    TESTS_BIN="${BUILD_DIR}/tests/monitoring_system_tests"
fi
if [[ ! -x "${THREAD_BIN}" ]]; then
    THREAD_BIN="${BUILD_DIR}/tests/monitoring_thread_safety_test"
fi

if [[ ! -x "${TESTS_BIN}" ]]; then
    echo "Error: monitoring_system_tests not found in ${BUILD_DIR}" >&2
    exit 1
fi

STOP=0
CHILD_PID=""

handle_signal() {
    STOP=1
    if [[ -n "${CHILD_PID}" ]]; then
        kill -TERM "${CHILD_PID}" 2>/dev/null || true
    fi
}

trap '' PIPE
trap handle_signal TERM INT

run_step() {
    if [[ "${STOP}" -ne 0 ]]; then
        return 0
    fi
    "$@" >/dev/null 2>&1 &
    CHILD_PID=$!
    local rc=0
    wait "${CHILD_PID}" || rc=$?
    CHILD_PID=""
    if [[ "${STOP}" -ne 0 ]]; then
        return 0
    fi
    if [[ "${rc}" -ne 0 ]]; then
        echo "Soak step failed (rc=${rc}): $*" >&2
        exit "${rc}"
    fi
}

while [[ "${STOP}" -eq 0 ]]; do
    run_step "${TESTS_BIN}" --gtest_filter="CardinalityResilienceTest.*:MetricStorageTest.*"
    if [[ -x "${THREAD_BIN}" ]]; then
        run_step "${THREAD_BIN}"
    fi
done

exit 0
