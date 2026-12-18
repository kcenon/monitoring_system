#pragma once

// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.


/**
 * @file http_transport.h
 * @brief HTTP transport layer for trace exporters
 *
 * This file provides HTTP client abstraction for sending trace data
 * to Jaeger, Zipkin, and OTLP backends.
 */

#include "../core/result_types.h"
#include "../core/error_codes.h"
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <chrono>
#include <memory>
#include <functional>
#include <iostream>

#ifdef MONITORING_HAS_NETWORK_SYSTEM
#include <kcenon/network/facade/http_facade.h>
#endif

namespace kcenon { namespace monitoring {

/**
 * @struct http_request
 * @brief HTTP request configuration
 */
struct http_request {
    std::string url;
    std::string method{"POST"};
    std::unordered_map<std::string, std::string> headers;
    std::vector<uint8_t> body;
    std::chrono::milliseconds timeout{30000};
    bool enable_compression{false};
};

/**
 * @struct http_response
 * @brief HTTP response data
 */
struct http_response {
    int status_code{0};
    std::string status_message;
    std::unordered_map<std::string, std::string> headers;
    std::vector<uint8_t> body;
    std::chrono::milliseconds elapsed{0};
};

/**
 * @class http_transport
 * @brief Abstract HTTP transport interface
 */
class http_transport {
public:
    virtual ~http_transport() = default;

    /**
     * @brief Send HTTP request and receive response
     */
    virtual common::Result<http_response> send(const http_request& request) = 0;

    /**
     * @brief Check if transport is available
     */
    virtual bool is_available() const = 0;

    /**
     * @brief Get transport name
     */
    virtual std::string name() const = 0;
};

/**
 * @class stub_http_transport
 * @brief Stub HTTP transport for testing
 *
 * This implementation simulates HTTP responses without actual network calls.
 * Useful for unit testing and when network is unavailable.
 */
class stub_http_transport : public http_transport {
private:
    std::function<http_response(const http_request&)> response_handler_;
    bool simulate_success_{true};

public:
    stub_http_transport() = default;

    /**
     * @brief Set custom response handler for testing
     */
    void set_response_handler(std::function<http_response(const http_request&)> handler) {
        response_handler_ = std::move(handler);
    }

    /**
     * @brief Set whether to simulate success or failure
     */
    void set_simulate_success(bool success) {
        simulate_success_ = success;
    }

    common::Result<http_response> send(const http_request& request) override {
        if (response_handler_) {
            return common::ok(response_handler_(request));
        }

        http_response response;
        if (simulate_success_) {
            response.status_code = 202; // Accepted
            response.status_message = "Accepted";
        } else {
            response.status_code = 503; // Service Unavailable
            response.status_message = "Service Unavailable";
        }
        response.elapsed = std::chrono::milliseconds(10);

        return common::ok(response);
    }

    bool is_available() const override {
        return true;
    }

    std::string name() const override {
        return "stub";
    }
};

/**
 * @class simple_http_client
 * @brief Simple HTTP client using basic socket operations
 *
 * This implementation provides basic HTTP functionality without external dependencies.
 * For production use, consider integrating a full HTTP library like libcurl or cpp-httplib.
 */
class simple_http_client : public http_transport {
private:
    std::chrono::milliseconds default_timeout_{30000};
    bool use_tls_{false};

public:
    explicit simple_http_client(std::chrono::milliseconds timeout = std::chrono::milliseconds(30000))
        : default_timeout_(timeout) {}

    common::Result<http_response> send(const http_request& request) override {
        // Parse URL to extract host, port, and path
        auto url_parts = parse_url(request.url);
        if (!url_parts.valid) {
            error_info err(monitoring_error_code::invalid_configuration,
                          "Invalid URL: " + request.url);
            return common::Result<http_response>::err(err.to_common_error());
        }

        use_tls_ = url_parts.scheme == "https";

        // No real HTTP transport available. Return error instead of
        // fake 202 success, so callers know data was NOT sent.
        // Build with MONITORING_WITH_NETWORK_SYSTEM=ON for real transport.
        static bool warned = false;
        if (!warned)
        {
            std::cerr << "[monitoring_system] WARNING: Trace export configured but no HTTP "
                      << "transport available. Build with MONITORING_WITH_NETWORK_SYSTEM=ON "
                      << "or provide a real http_transport implementation. "
                      << "Trace data is NOT being exported.\n";
            warned = true;
        }

        error_info err(monitoring_error_code::invalid_configuration,
                      "No HTTP transport available (stub mode)");
        return common::Result<http_response>::err(err.to_common_error());
    }

    bool is_available() const override {
        // Stub transport cannot actually send data
        return false;
    }

    std::string name() const override {
        return "stub";
    }

private:
    struct url_parts {
        std::string scheme;
        std::string host;
        int port{80};
        std::string path;
        bool valid{false};
    };

    url_parts parse_url(const std::string& url) {
        url_parts parts;

        // Find scheme
        auto scheme_end = url.find("://");
        if (scheme_end == std::string::npos) {
            return parts;
        }
        parts.scheme = url.substr(0, scheme_end);

        // Find host and port
        auto host_start = scheme_end + 3;
        auto path_start = url.find('/', host_start);
        if (path_start == std::string::npos) {
            path_start = url.length();
        }

        auto host_port = url.substr(host_start, path_start - host_start);
        auto colon_pos = host_port.find(':');
        if (colon_pos != std::string::npos) {
            parts.host = host_port.substr(0, colon_pos);
            try {
                parts.port = std::stoi(host_port.substr(colon_pos + 1));
            } catch (...) {
                return parts;
            }
        } else {
            parts.host = host_port;
            parts.port = (parts.scheme == "https") ? 443 : 80;
        }

        // Extract path
        if (path_start < url.length()) {
            parts.path = url.substr(path_start);
        } else {
            parts.path = "/";
        }

        parts.valid = !parts.host.empty();
        return parts;
    }
};

#ifdef MONITORING_HAS_NETWORK_SYSTEM
/**
 * @class network_http_transport
 * @brief HTTP transport implementation using network_system
 *
 * This implementation provides real HTTP functionality by delegating
 * to kcenon::network::facade::http_facade.
 */
class network_http_transport : public http_transport {
private:
    std::chrono::milliseconds timeout_;

public:
    explicit network_http_transport(std::chrono::milliseconds timeout = std::chrono::milliseconds(30000))
        : timeout_(timeout) {}

    common::Result<http_response> send(const http_request& request) override {
        if (request.method != "GET" && request.method != "POST" && request.method != "PUT" &&
            request.method != "DELETE" && request.method != "HEAD" && request.method != "PATCH") {
            return common::make_error<http_response>(
                static_cast<int>(monitoring_error_code::invalid_configuration),
                "Unsupported HTTP method: " + request.method);
        }

        kcenon::network::facade::http_facade::client_config cfg{};
        cfg.timeout = request.timeout.count() > 0 ? request.timeout : timeout_;
        cfg.enable_gzip = request.enable_compression;

        std::string rest = request.url;
        bool tls = false;
        uint16_t default_port = 80;
        if (rest.rfind("https://", 0) == 0) {
            tls = true;
            default_port = 443;
            rest.erase(0, 8);
        } else if (rest.rfind("http://", 0) == 0) {
            rest.erase(0, 7);
        }

        std::string authority = rest;
        std::string target = "/";
        if (const auto slash = rest.find('/'); slash != std::string::npos) {
            authority = rest.substr(0, slash);
            target = rest.substr(slash);
        }

        std::string host = authority;
        uint16_t port = default_port;
        if (!authority.empty() && authority.front() == '[') {
            const auto rb = authority.find(']');
            if (rb == std::string::npos) {
                return common::make_error<http_response>(
                    static_cast<int>(monitoring_error_code::invalid_configuration),
                    "Malformed IPv6 URL authority: " + request.url);
            }
            host = authority.substr(1, rb - 1);
            if (rb + 1 < authority.size() && authority[rb + 1] == ':') {
                port = static_cast<uint16_t>(std::stoi(authority.substr(rb + 2)));
            }
        } else if (const auto colon = authority.rfind(':'); colon != std::string::npos) {
            host = authority.substr(0, colon);
            port = static_cast<uint16_t>(std::stoi(authority.substr(colon + 1)));
        }

        cfg.host = std::move(host);
        cfg.port = port;
        cfg.use_tls = tls;

        kcenon::network::http::http_request net_req{};
        net_req.method = request.method;
        net_req.target = std::move(target);
        net_req.body = request.body;
        net_req.headers.assign(request.headers.begin(), request.headers.end());

        auto net_result = kcenon::network::facade::http_facade::send_request(cfg, net_req);

        if (!net_result.is_ok()) {
            return common::make_error<http_response>(
                static_cast<int>(monitoring_error_code::operation_failed),
                "HTTP request failed: " + net_result.error().message);
        }

        const auto& net_resp = net_result.value();
        http_response response;
        response.status_code = net_resp.status_code;
        response.status_message = net_resp.reason;
        response.body = net_resp.body;

        for (const auto& [key, value] : net_resp.headers) {
            response.headers[key] = value;
        }

        return common::ok(response);
    }

    bool is_available() const override {
        return true;
    }

    std::string name() const override {
        return "network_system";
    }
};
#endif // MONITORING_HAS_NETWORK_SYSTEM

/**
 * @brief Create default HTTP transport
 *
 * Returns a network_system-based transport if available,
 * otherwise falls back to a stub implementation.
 */
inline std::unique_ptr<http_transport> create_default_transport() {
#ifdef MONITORING_HAS_NETWORK_SYSTEM
    return std::make_unique<network_http_transport>();
#else
    return std::make_unique<simple_http_client>();
#endif
}

/**
 * @brief Create stub HTTP transport for testing
 */
inline std::unique_ptr<stub_http_transport> create_stub_transport() {
    return std::make_unique<stub_http_transport>();
}

#ifdef MONITORING_HAS_NETWORK_SYSTEM
/**
 * @brief Create network_system-based HTTP transport
 */
inline std::unique_ptr<network_http_transport> create_network_transport(
    std::chrono::milliseconds timeout = std::chrono::milliseconds(30000)) {
    return std::make_unique<network_http_transport>(timeout);
}
#endif

} } // namespace kcenon::monitoring
