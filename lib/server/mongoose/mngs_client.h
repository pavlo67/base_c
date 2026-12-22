#ifndef BASE_MONGOOSE_MNGS_CLIENT_H
#define BASE_MONGOOSE_MNGS_CLIENT_H

#include <cstdint>
#include <string>

struct HttpClientResponse {
    int status = 0;     // 0: no response (connection failure or timeout)
    std::string body;
};

// A blocking HTTP/1.1 request with a 2 s timeout.
HttpClientResponse sendHttpRequest(const std::string& host, uint16_t port,
                                   const std::string& method, const std::string& path,
                                   const std::string& body = {}, const std::string& contentType = {}, bool logFailures = true);

#endif // BASE_MONGOOSE_MNGS_CLIENT_H
