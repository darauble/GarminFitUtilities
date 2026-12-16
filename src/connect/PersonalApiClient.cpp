#include "PersonalApiClient.hpp"

#include <json/json.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>
#include <sstream>
#include <thread>

namespace darauble::connect {

namespace {

const char* kTokenPath = "/personalapitoken-service/personal-api/personal-api-key/token";
const char* kListPath = "/activitylist-service/activities/search/activities";
const char* kDownloadPath = "/download-service/files/activity/";

constexpr int kMaxRetryAfterSeconds = 60;
constexpr int kDefaultRetryAfterSeconds = 10;
constexpr int kMaxPages = 100;

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

bool parseJson(const std::string& text, Json::Value& root, std::string& error) {
    Json::CharReaderBuilder b;
    std::unique_ptr<Json::CharReader> reader(b.newCharReader());
    std::string errs;
    if (!reader->parse(text.data(), text.data() + text.size(), &root, &errs)) {
        error = "invalid JSON: " + errs;
        return false;
    }
    return true;
}

// First line of a response body, shortened; for error messages.
std::string snippet(const std::string& body) {
    std::string s = body.substr(0, body.find('\n'));
    s = trim(s);
    if (s.size() > 160) s = s.substr(0, 157) + "...";
    return s;
}

std::string redact(std::string s, const std::string& secret) {
    if (secret.size() < 4) return s;
    for (size_t p; (p = s.find(secret)) != std::string::npos;) s.replace(p, secret.size(), "<redacted>");
    return s;
}

} // namespace

PersonalApiClient::PersonalApiClient(IHttpClient& http, std::string apiKey, std::string baseUrl)
    : m_http(http), m_apiKey(std::move(apiKey)), m_baseUrl(std::move(baseUrl)) {
    while (!m_baseUrl.empty() && m_baseUrl.back() == '/') m_baseUrl.pop_back();
    m_sleep = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
}

std::string PersonalApiClient::DescribeError(const HttpResponse& r, const std::string& what) {
    std::ostringstream o;
    o << what << " failed: ";
    if (r.status == 0) {
        o << "network error (" << (r.error.empty() ? "no response" : r.error) << ")";
        return o.str();
    }
    o << "HTTP " << r.status;
    switch (r.status) {
        case 400: o << " (bad request)"; break;
        case 401: o << " (unauthorized - is the Personal API key valid and not expired?)"; break;
        case 403: o << " (forbidden - the key has no access to this resource)"; break;
        case 404: o << " (not found)"; break;
        case 429: o << " (Too many requests - Garmin rate limit hit, try again later)"; break;
        default:
            if (r.status >= 500) o << " (Garmin server error, try again later)";
            break;
    }
    std::string body = snippet(r.body);
    if (!body.empty() && r.status != 401) o << ": " << body;
    return o.str();
}

void PersonalApiClient::Pace() {
    if (!m_firstRequest && m_delayMs > 0 && m_sleep) m_sleep(m_delayMs);
    m_firstRequest = false;
}

bool PersonalApiClient::Authenticate(std::string& error) {
    m_token.clear();
    if (m_apiKey.empty()) {
        error = "No Personal API key configured (Settings -> Personal API Key).";
        return false;
    }
    Pace();
    HttpResponse r = m_http.Post(m_baseUrl + kTokenPath, {"Authorization: ApiKey " + m_apiKey,
                                                          "Accept: */*"}, "");
    if (r.status != 200) {
        error = redact(DescribeError(r, "Authentication"), m_apiKey);
        return false;
    }
    std::string body = trim(r.body);
    if (!body.empty() && body.front() == '{') {
        Json::Value root;
        std::string jerr;
        if (parseJson(body, root, jerr)) {
            for (const char* k : {"access_token", "accessToken", "token"}) {
                if (root.isMember(k) && root[k].isString()) { body = root[k].asString(); break; }
            }
        }
    }
    if (body.empty() || body.front() == '{' ||
        std::any_of(body.begin(), body.end(), [](unsigned char c) { return std::isspace(c); })) {
        error = "Authentication failed: unexpected token response.";
        return false;
    }
    m_token = body;
    return true;
}

HttpResponse PersonalApiClient::AuthorizedGet(const std::string& url) {
    std::string err;
    if (m_token.empty() && !Authenticate(err)) {
        HttpResponse r;
        r.status = -1;
        r.error = err;
        return r;
    }
    bool reauthed = false, waited = false;
    while (true) {
        Pace();
        HttpResponse r = m_http.Get(url, {"Authorization: Bearer " + m_token, "Accept: */*"});
        if (r.status == 401 && !reauthed) {
            reauthed = true;
            if (!Authenticate(err)) {
                r.status = -1;
                r.error = err;
                return r;
            }
            continue;
        }
        if (r.status == 429 && !waited) {
            waited = true;
            long s = r.retryAfterSeconds >= 0 ? r.retryAfterSeconds : kDefaultRetryAfterSeconds;
            s = std::min<long>(s, kMaxRetryAfterSeconds);
            if (m_sleep) m_sleep(static_cast<int>(s * 1000));
            continue;
        }
        return r;
    }
}

bool PersonalApiClient::ParseActivityList(const std::string& json, std::vector<RemoteActivity>& out,
                                          std::string& error) {
    Json::Value root;
    if (!parseJson(json, root, error)) return false;
    if (!root.isArray()) {
        error = "unexpected activity list response (not a JSON array)";
        return false;
    }
    for (const auto& a : root) {
        if (!a.isObject() || !a.isMember("activityId")) continue;
        RemoteActivity ra;
        ra.id = a["activityId"].asInt64();
        ra.name = a.get("activityName", "").asString();
        ra.startTimeLocal = a.get("startTimeLocal", "").asString();
        ra.startTimeGmt = a.get("startTimeGMT", "").asString();
        if (a.isMember("activityType") && a["activityType"].isObject()) {
            ra.typeKey = a["activityType"].get("typeKey", "").asString();
        }
        ra.manual = a.get("manualActivity", false).asBool();
        out.push_back(std::move(ra));
    }
    return true;
}

bool PersonalApiClient::ListActivities(const std::string& startDate, const std::string& endDate,
                                       std::vector<RemoteActivity>& out, std::string& error) {
    out.clear();
    for (int page = 0; page < kMaxPages; ++page) {
        std::ostringstream url;
        url << m_baseUrl << kListPath << "?startDate=" << startDate << "&endDate=" << endDate
            << "&start=" << page * kPageSize << "&limit=" << kPageSize
            << "&sortOrder=asc&excludeChildren=true";
        HttpResponse r = AuthorizedGet(url.str());
        if (r.status == -1) { error = r.error; return false; }
        if (r.status != 200) {
            error = redact(DescribeError(r, "Activity list"), m_token);
            return false;
        }
        std::vector<RemoteActivity> batch;
        std::string perr;
        if (!ParseActivityList(r.body, batch, perr)) {
            error = "Activity list failed: " + perr;
            return false;
        }
        const size_t n = batch.size();
        out.insert(out.end(), batch.begin(), batch.end());
        if (n < static_cast<size_t>(kPageSize)) return true;
    }
    error = "Activity list failed: too many pages";
    return false;
}

bool PersonalApiClient::DownloadOriginal(int64_t activityId, std::string& zipBytes, std::string& error) {
    HttpResponse r = AuthorizedGet(m_baseUrl + kDownloadPath + std::to_string(activityId));
    if (r.status == -1) { error = r.error; return false; }
    if (r.status != 200) {
        error = redact(DescribeError(r, "Download of activity " + std::to_string(activityId)), m_token);
        return false;
    }
    zipBytes = std::move(r.body);
    return true;
}

} // namespace darauble::connect
