// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Json.h"
#include "core/Result.h"

namespace net {

/// Sets up curl (TLS through wolfSSL) and finds the system's CA certificates ($SSL_CERT_FILE, else the usual
/// bundle paths). Call once from main before any request.
core::Status init();

struct Request {
    std::string url;
    std::vector<std::string> headers;  ///< "Name: value"
    std::string method = "GET";
    std::string body;
    bool allowErrorStatus = false;  ///< return 4xx/5xx responses instead of failing
};

struct Response {
    long status = 0;
    std::string body;
    std::string etag;
    std::string lastModified;
    std::string effectiveUrl;  ///< after redirects
    std::map<std::string, std::string> headers;  ///< of the last response, names in lowercase
};

/// Blocking request (redirects followed, retried on network errors up to NetworkRetryLimit times, timeouts from
/// RequestTimeout). 4xx/5xx fail with "<url>: <status> <reason>." unless allowErrorStatus. Honours the proxy
/// and UserAgentOverride settings. \a job (optional) is only checked for cancellation.
core::Result<Response> request(const Request& request, core::Job* job = nullptr);
core::Result<std::string> get(const std::string& url, const std::vector<std::string>& headers = {}, core::Job* job = nullptr);
core::Result<core::Json> getJson(const std::string& url, const std::vector<std::string>& headers = {}, core::Job* job = nullptr);
core::Result<core::Json> postJson(const std::string& url, const core::Json& body, const std::vector<std::string>& headers = {},
                                  core::Job* job = nullptr);

/// A GET cached in \a cacheFile: a copy younger than \a maxAge is used as is; an older one is revalidated
/// (ETag / Last-Modified, kept in "<cacheFile>.etag"); when offline or the server fails, any old copy is used.
core::Result<std::string> cachedGet(const std::string& url, const std::filesystem::path& cacheFile, std::chrono::seconds maxAge,
                                    core::Job* job = nullptr);

struct Download {
    std::string url;
    std::filesystem::path target;
    std::string sha1;    ///< expected digests (lowercase hex), any may be empty
    std::string sha256;
    std::string sha512;
    std::int64_t size = -1;  ///< expected size, -1 unknown
    std::vector<std::string> headers;
};

/// Downloads in parallel (NumberOfConcurrentDownloads), each to a temp file that is checked and renamed into
/// place. A target that already exists and matches the given digest (or size, if no digest) is skipped; without
/// either it's downloaded again. Reports job.step("download", "Downloading <n> of <total> <what>") and progress.
/// Fails with the first error after the others finish; "Cancelled." when the job is cancelled.
core::Status downloadAll(std::vector<Download> downloads, core::Job& job, const std::string& what = "files");

/// Percent-encodes everything except unreserved characters (for query parameters).
std::string urlEncode(std::string_view text);

}  // namespace net
