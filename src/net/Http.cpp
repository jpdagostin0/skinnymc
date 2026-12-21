// SPDX-License-Identifier: GPL-3.0-only
#include "net/Http.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

#include <curl/curl.h>

#include "core/BuildInfo.h"
#include "core/Config.h"
#include "core/Fs.h"
#include "core/Hash.h"

namespace net {

namespace {

std::string g_caBundle;

std::string userAgent()
{
    const auto override = core::globalConfig().getString("UserAgentOverride");
    return override.empty() ? core::build::userAgent : override;
}

struct Easy {
    CURL* handle = curl_easy_init();
    curl_slist* headers = nullptr;
    ~Easy()
    {
        curl_slist_free_all(headers);
        curl_easy_cleanup(handle);
    }
};

int abortIfCancelled(void* job, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
    return job && static_cast<core::Job*>(job)->cancelled() ? 1 : 0;
}

/// Common options: TLS, timeouts, proxy, user agent, redirects, headers.
void configure(Easy& easy, const std::string& url, const std::vector<std::string>& headers, core::Job* job)
{
    auto& config = core::globalConfig();
    CURL* h = easy.handle;
    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(h, CURLOPT_USERAGENT, userAgent().c_str());
    curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");  // whatever curl can decode (gzip, deflate)
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    if (!g_caBundle.empty()) {
        curl_easy_setopt(h, CURLOPT_CAINFO, g_caBundle.c_str());
    }
    const long timeout = std::max(5, config.getInt("RequestTimeout"));
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, timeout);
    // a transfer that stalls below 1 byte/s for the timeout fails; big downloads may take as long as they need
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, timeout);
    const auto proxyType = config.getString("ProxyType");
    if (proxyType == "HTTP" || proxyType == "SOCKS5") {
        const auto proxy = (proxyType == "HTTP" ? "http://" : "socks5h://") + config.getString("ProxyAddr") + ":" +
                           std::to_string(config.getInt("ProxyPort"));
        curl_easy_setopt(h, CURLOPT_PROXY, proxy.c_str());
        if (const auto user = config.getString("ProxyUser"); !user.empty()) {
            curl_easy_setopt(h, CURLOPT_PROXYUSERNAME, user.c_str());
            curl_easy_setopt(h, CURLOPT_PROXYPASSWORD, config.getString("ProxyPass").c_str());
        }
    } else if (proxyType == "None") {
        curl_easy_setopt(h, CURLOPT_PROXY, "");
    }
    for (const auto& header : headers) {
        easy.headers = curl_slist_append(easy.headers, header.c_str());
    }
    curl_easy_setopt(h, CURLOPT_HTTPHEADER, easy.headers);
    curl_easy_setopt(h, CURLOPT_XFERINFOFUNCTION, abortIfCancelled);
    curl_easy_setopt(h, CURLOPT_XFERINFODATA, job);
    curl_easy_setopt(h, CURLOPT_NOPROGRESS, 0L);
}

std::size_t appendBody(char* data, std::size_t size, std::size_t count, void* out)
{
    static_cast<std::string*>(out)->append(data, size * count);
    return size * count;
}

std::size_t readHeader(char* data, std::size_t size, std::size_t count, void* out)
{
    auto* response = static_cast<Response*>(out);
    std::string_view line(data, size * count);
    auto take = [&](std::string_view name, std::string& field) {
        if (line.size() > name.size() && strncasecmp(line.data(), name.data(), name.size()) == 0) {
            auto value = line.substr(name.size());
            while (!value.empty() && (value.front() == ' ')) value.remove_prefix(1);
            while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' ')) value.remove_suffix(1);
            field = value;
        }
    };
    if (line.starts_with("HTTP/")) {
        response->etag.clear();
        response->lastModified.clear();
        response->headers.clear();
    }
    take("etag:", response->etag);
    take("last-modified:", response->lastModified);
    if (const auto colon = line.find(':'); colon != std::string_view::npos && colon > 0) {
        std::string name(line.substr(0, colon));
        std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        take(name + ":", response->headers[name]);
    }
    return size * count;
}

bool transient(CURLcode code)
{
    return code == CURLE_COULDNT_CONNECT || code == CURLE_OPERATION_TIMEDOUT || code == CURLE_RECV_ERROR ||
           code == CURLE_SEND_ERROR || code == CURLE_GOT_NOTHING || code == CURLE_PARTIAL_FILE || code == CURLE_COULDNT_RESOLVE_HOST ||
           code == CURLE_HTTP2 || code == CURLE_SSL_CONNECT_ERROR;
}

std::string statusText(long status)
{
    switch (status) {
        case 400: return "400 Bad Request";
        case 401: return "401 Unauthorized";
        case 403: return "403 Forbidden";
        case 404: return "404 Not Found";
        case 429: return "429 Too Many Requests";
        case 500: return "500 Internal Server Error";
        case 502: return "502 Bad Gateway";
        case 503: return "503 Service Unavailable";
        default: return std::to_string(status);
    }
}

std::string describe(const std::string& url, CURLcode code, const char* detail)
{
    std::string message = url + ": " + curl_easy_strerror(code);
    if (detail && *detail) {
        message += " (" + std::string(detail) + ")";
    }
    return message + ".";
}

}  // namespace

core::Status init()
{
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        return core::fail("Couldn't initialise the network library.");
    }
    if (const char* env = std::getenv("SSL_CERT_FILE"); env && *env) {
        g_caBundle = env;
        return {};
    }
    static constexpr const char* s_bundles[] = {
        "/etc/ssl/certs/ca-certificates.crt",                 // Debian, Ubuntu, Arch, Void, Alpine, Gentoo
        "/etc/pki/tls/certs/ca-bundle.crt",                   // Fedora, RHEL
        "/etc/ssl/ca-bundle.pem",                             // openSUSE
        "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",  // RHEL
        "/etc/ssl/cert.pem",                                  // macOS, OpenBSD, Alpine
        "/usr/local/share/certs/ca-root-nss.crt",             // FreeBSD
        "/etc/ssl/certs.pem",                                 // Void
    };
    for (const auto* bundle : s_bundles) {
        if (std::filesystem::exists(bundle)) {
            g_caBundle = bundle;
            return {};
        }
    }
    return core::fail("Couldn't find the system's CA certificates; set SSL_CERT_FILE to a PEM bundle.");
}

core::Result<Response> request(const Request& req, core::Job* job)
{
    const int retries = std::max(0, core::globalConfig().getInt("NetworkRetryLimit"));
    for (int attempt = 0;; ++attempt) {
        Easy easy;
        Response response;
        char error[CURL_ERROR_SIZE] = {};
        configure(easy, req.url, req.headers, job);
        curl_easy_setopt(easy.handle, CURLOPT_ERRORBUFFER, error);
        curl_easy_setopt(easy.handle, CURLOPT_WRITEFUNCTION, appendBody);
        curl_easy_setopt(easy.handle, CURLOPT_WRITEDATA, &response.body);
        curl_easy_setopt(easy.handle, CURLOPT_HEADERFUNCTION, readHeader);
        curl_easy_setopt(easy.handle, CURLOPT_HEADERDATA, &response);
        if (req.method != "GET") {
            curl_easy_setopt(easy.handle, CURLOPT_CUSTOMREQUEST, req.method.c_str());
        }
        if (!req.body.empty() || req.method == "POST") {
            curl_easy_setopt(easy.handle, CURLOPT_POSTFIELDS, req.body.c_str());
            curl_easy_setopt(easy.handle, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(req.body.size()));
        }
        const CURLcode code = curl_easy_perform(easy.handle);
        if (job && job->cancelled()) {
            return core::fail("Cancelled.");
        }
        if (code != CURLE_OK) {
            if (transient(code) && attempt < retries) {
                continue;
            }
            return core::fail(describe(req.url, code, error));
        }
        curl_easy_getinfo(easy.handle, CURLINFO_RESPONSE_CODE, &response.status);
        char* effective = nullptr;
        curl_easy_getinfo(easy.handle, CURLINFO_EFFECTIVE_URL, &effective);
        response.effectiveUrl = effective ? effective : req.url;
        if (response.status >= 500 && attempt < retries) {
            continue;
        }
        if (response.status >= 400 && !req.allowErrorStatus) {
            return core::fail(req.url + ": " + statusText(response.status) + ".");
        }
        return response;
    }
}

core::Result<std::string> get(const std::string& url, const std::vector<std::string>& headers, core::Job* job)
{
    auto response = request({ url, headers }, job);
    if (!response) {
        return core::fail(response.error());
    }
    return std::move(response->body);
}

core::Result<core::Json> getJson(const std::string& url, const std::vector<std::string>& headers, core::Job* job)
{
    auto headersWithAccept = headers;
    headersWithAccept.emplace_back("Accept: application/json");
    auto body = get(url, headersWithAccept, job);
    if (!body) {
        return core::fail(body.error());
    }
    return core::parseJson(*body, url);
}

core::Result<core::Json> postJson(const std::string& url, const core::Json& body, const std::vector<std::string>& headers, core::Job* job)
{
    auto allHeaders = headers;
    allHeaders.emplace_back("Content-Type: application/json");
    allHeaders.emplace_back("Accept: application/json");
    auto response = request({ url, allHeaders, "POST", body.dump() }, job);
    if (!response) {
        return core::fail(response.error());
    }
    return core::parseJson(response->body, url);
}

core::Result<std::string> cachedGet(const std::string& url, const std::filesystem::path& cacheFile, std::chrono::seconds maxAge,
                                    core::Job* job)
{
    std::error_code error;
    const bool cached = std::filesystem::exists(cacheFile, error);
    if (cached) {
        const auto age = std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(cacheFile, error);
        if (!error && age < maxAge) {
            if (auto text = core::fs::readText(cacheFile)) {
                return text;
            }
        }
    }
    const auto etagFile = std::filesystem::path(cacheFile.string() + ".etag");
    std::vector<std::string> headers;
    if (cached) {
        if (auto stored = core::fs::readText(etagFile)) {
            const auto nl = stored->find('\n');
            const auto etag = stored->substr(0, nl);
            const auto modified = nl == std::string::npos ? std::string() : stored->substr(nl + 1);
            if (!etag.empty()) headers.push_back("If-None-Match: " + etag);
            if (!modified.empty()) headers.push_back("If-Modified-Since: " + modified);
        }
    }
    auto response = request({ url, headers, "GET", {}, true }, job);
    if (response && response->status == 304 && cached) {
        std::filesystem::last_write_time(cacheFile, std::filesystem::file_time_type::clock::now(), error);
        return core::fs::readText(cacheFile);
    }
    if (response && response->status < 400) {
        SKINNY_TRY(core::fs::writeAtomic(cacheFile, response->body));
        (void)core::fs::writeAtomic(etagFile, response->etag + "\n" + response->lastModified);
        return std::move(response->body);
    }
    if (cached) {
        return core::fs::readText(cacheFile);  // offline or the server failed: the old copy
    }
    if (!response) {
        return core::fail(response.error());
    }
    return core::fail(url + ": " + statusText(response->status) + ".");
}

namespace {

/// Whether \a target is already the expected file.
bool upToDate(const Download& download)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(download.target, error)) {
        return false;
    }
    using core::hash::Algorithm;
    if (!download.sha1.empty()) {
        auto digest = core::hash::fileDigest(Algorithm::Sha1, download.target);
        return digest && *digest == download.sha1;
    }
    if (!download.sha256.empty()) {
        auto digest = core::hash::fileDigest(Algorithm::Sha256, download.target);
        return digest && *digest == download.sha256;
    }
    if (!download.sha512.empty()) {
        auto digest = core::hash::fileDigest(Algorithm::Sha512, download.target);
        return digest && *digest == download.sha512;
    }
    if (download.size >= 0) {
        return static_cast<std::int64_t>(std::filesystem::file_size(download.target, error)) == download.size;
    }
    return false;
}

core::Status fetchOne(const Download& download, core::Job& job)
{
    SKINNY_TRY(core::fs::ensureDir(download.target.parent_path()));
    const auto temp = std::filesystem::path(download.target.string() + ".part");
    const int retries = std::max(0, core::globalConfig().getInt("NetworkRetryLimit"));
    for (int attempt = 0;; ++attempt) {
        FILE* out = std::fopen(temp.c_str(), "wb");
        if (!out) {
            return core::fail("Couldn't write " + temp.string() + ".");
        }
        Easy easy;
        char error[CURL_ERROR_SIZE] = {};
        configure(easy, download.url, download.headers, &job);
        curl_easy_setopt(easy.handle, CURLOPT_ERRORBUFFER, error);
        curl_easy_setopt(easy.handle, CURLOPT_WRITEDATA, out);
        curl_easy_setopt(easy.handle, CURLOPT_FAILONERROR, 1L);
        const CURLcode code = curl_easy_perform(easy.handle);
        std::fclose(out);
        if (job.cancelled()) {
            std::filesystem::remove(temp);
            return core::fail("Cancelled.");
        }
        if (code != CURLE_OK) {
            std::filesystem::remove(temp);
            if ((transient(code) || code == CURLE_HTTP_RETURNED_ERROR) && attempt < retries) {
                long status = 0;
                curl_easy_getinfo(easy.handle, CURLINFO_RESPONSE_CODE, &status);
                if (status < 400 || status >= 500 || status == 429) {
                    continue;
                }
            }
            return core::fail("Couldn't download " + download.url + ": " + curl_easy_strerror(code) +
                              (*error ? " (" + std::string(error) + ")" : std::string()) + ".");
        }
        Download check = download;
        check.target = temp;
        if (!download.sha1.empty() || !download.sha256.empty() || !download.sha512.empty() || download.size >= 0) {
            if (!upToDate(check)) {
                std::filesystem::remove(temp);
                if (attempt < retries) {
                    continue;
                }
                return core::fail("The download of " + download.url + " is damaged (its checksum doesn't match).");
            }
        }
        std::error_code renameError;
        std::filesystem::rename(temp, download.target, renameError);
        if (renameError) {
            return core::fail("Couldn't save " + download.target.string() + ": " + renameError.message() + ".");
        }
        return {};
    }
}

}  // namespace

core::Status downloadAll(std::vector<Download> downloads, core::Job& job, const std::string& what)
{
    std::erase_if(downloads, [](const Download& d) { return upToDate(d); });
    const auto total = static_cast<std::int64_t>(downloads.size());
    if (total == 0) {
        return {};
    }
    std::atomic<std::size_t> next = 0;
    std::atomic<std::int64_t> done = 0;
    std::mutex errorMutex;
    std::string firstError;
    const int workers = std::clamp(core::globalConfig().getInt("NumberOfConcurrentDownloads"), 1, 32);
    job.step("download", "Downloading " + std::to_string(total) + " " + what);
    {
        std::vector<std::jthread> threads;
        for (int t = 0; t < std::min<std::int64_t>(workers, total); ++t) {
            threads.emplace_back([&] {
                for (std::size_t i; (i = next++) < downloads.size();) {
                    {
                        std::lock_guard lock(errorMutex);
                        if (!firstError.empty() || job.cancelled()) {
                            return;
                        }
                    }
                    if (auto status = fetchOne(downloads[i], job); !status) {
                        std::lock_guard lock(errorMutex);
                        if (firstError.empty()) {
                            firstError = status.error();
                        }
                        return;
                    }
                    const auto finished = ++done;
                    job.step("download", "Downloading " + std::to_string(finished) + " of " + std::to_string(total) + " " + what);
                    job.progress(finished, total);
                }
            });
        }
    }
    if (job.cancelled()) {
        return core::fail("Cancelled.");
    }
    if (!firstError.empty()) {
        return core::fail(firstError);
    }
    return {};
}

std::string urlEncode(std::string_view text)
{
    std::string out;
    for (const char c : text) {
        const auto ch = static_cast<unsigned char>(c);
        if (std::isalnum(ch) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += c;
        } else {
            char buffer[4];
            std::snprintf(buffer, sizeof buffer, "%%%02X", ch);
            out += buffer;
        }
    }
    return out;
}

}  // namespace net
