#pragma once

#include "HttpClient.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace darauble::connect {

// One entry of /activitylist-service/activities/search/activities.
struct RemoteActivity {
    int64_t id = 0;
    std::string name;            // activityName (user may have renamed it in Connect)
    std::string startTimeLocal;  // "YYYY-MM-DD HH:MM:SS"
    std::string startTimeGmt;
    std::string typeKey;         // activityType.typeKey
    bool manual = false;         // manual entry: there is no file to download
};

/**
 * Garmin Connect Personal API client.
 *
 *  - The personal API key is exchanged for a 24 h access token:
 *    POST /personalapitoken-service/personal-api/personal-api-key/token
 *    with "Authorization: ApiKey <key>" (response: the raw JWT as text/plain).
 *  - Data calls carry "Authorization: Bearer <token>".
 *  - A 401 on a data call re-authenticates once; a 429 waits for Retry-After
 *    (capped) and retries once; everything else is reported as an error.
 *  - A small delay is kept between requests (no rate limits are documented).
 *
 * The API key and the token never appear in error messages.
 */
class PersonalApiClient {
public:
    static constexpr const char* kDefaultBaseUrl = "https://personal.connectapi.garmin.com";
    static constexpr int kPageSize = 99;

    PersonalApiClient(IHttpClient& http, std::string apiKey,
                      std::string baseUrl = kDefaultBaseUrl);

    bool Authenticate(std::string& error);
    bool IsAuthenticated() const { return !m_token.empty(); }

    // Activities whose LOCAL start date is in [startDate, endDate] (YYYY-MM-DD),
    // all pages, multisport children excluded (one file per multisport activity).
    bool ListActivities(const std::string& startDate, const std::string& endDate,
                        std::vector<RemoteActivity>& out, std::string& error);

    // Original upload as returned by Garmin: a ZIP archive.
    bool DownloadOriginal(int64_t activityId, std::string& zipBytes, std::string& error);

    // Test seams.
    void SetRequestDelayMs(int ms) { m_delayMs = ms; }
    void SetSleepFunction(std::function<void(int ms)> f) { m_sleep = std::move(f); }

    // Parses the activity list JSON; false + error on malformed JSON.
    static bool ParseActivityList(const std::string& json, std::vector<RemoteActivity>& out,
                                  std::string& error);

    // Human-readable error for a failed response.
    static std::string DescribeError(const HttpResponse& r, const std::string& what);

private:
    HttpResponse AuthorizedGet(const std::string& url);
    void Pace();

    IHttpClient& m_http;
    std::string m_apiKey;
    std::string m_baseUrl;
    std::string m_token;
    int m_delayMs = 300;
    bool m_firstRequest = true;
    std::function<void(int)> m_sleep;
};

} // namespace darauble::connect
