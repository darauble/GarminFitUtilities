#pragma once

#include <map>
#include <string>
#include <vector>

namespace darauble::connect {

struct HttpResponse {
    long status = 0;          // HTTP status; 0 = transport failure (see error)
    std::string body;
    std::string contentType;
    long retryAfterSeconds = -1;  // "Retry-After" header (seconds), -1 if absent
    std::string error;        // transport error text (DNS, TLS, timeout, ...)
};

using HttpHeaders = std::vector<std::string>;  // "Name: value" lines

// Minimal HTTP interface so the API client can be tested with a mock.
class IHttpClient {
public:
    virtual ~IHttpClient() = default;
    virtual HttpResponse Get(const std::string& url, const HttpHeaders& headers) = 0;
    virtual HttpResponse Post(const std::string& url, const HttpHeaders& headers,
                              const std::string& body) = 0;
};

// libcurl implementation (TLS verification on, redirects followed, timeouts).
class CurlHttpClient : public IHttpClient {
public:
    CurlHttpClient();
    ~CurlHttpClient() override;
    HttpResponse Get(const std::string& url, const HttpHeaders& headers) override;
    HttpResponse Post(const std::string& url, const HttpHeaders& headers,
                      const std::string& body) override;

private:
    HttpResponse Perform(const std::string& url, const HttpHeaders& headers,
                         bool post, const std::string& body);
};

} // namespace darauble::connect
