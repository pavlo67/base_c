#include "mngs_client.h"

#include <mongoose.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <utility>

namespace {
    struct ClientState {
        bool done = false;
        bool failed = false;
        int status = 0;
        std::string responseBody;
        std::string requestBody;
        std::string method;
        std::string path;
        std::string host;
        std::string contentType;
    };

    void clientHandler(mg_connection* connection, int event, void* eventData) {
        auto* state = static_cast<ClientState*>(connection->fn_data);
        if (state == nullptr) return;

        if (event == MG_EV_CONNECT) {
            if (state->requestBody.empty()) {
                mg_printf(connection,
                          "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n",
                          state->method.c_str(), state->path.c_str(), state->host.c_str());
            } else {
                mg_printf(connection,
                          "%s %s HTTP/1.1\r\nHost: %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n%s",
                          state->method.c_str(), state->path.c_str(), state->host.c_str(),
                          state->contentType.c_str(),
                          static_cast<unsigned long>(state->requestBody.size()),
                          state->requestBody.c_str());
            }
            return;
        }
        if (event == MG_EV_ERROR) {
            state->failed = true;
            state->done = true;
            return;
        }
        if (event == MG_EV_HTTP_MSG) {
            auto* message = static_cast<mg_http_message*>(eventData);
            state->status = mg_http_status(message);
            if (message->body.len != 0) state->responseBody.assign(message->body.buf, message->body.len);
            state->done = true;
            connection->is_closing = 1;
        }
    }
} // namespace

constexpr const char* ON_SEND_HTTP_REQUEST = "[sendHttpRequest()]";

HttpClientResponse sendHttpRequest(const std::string& host, uint16_t port,
                                   const std::string& method, const std::string& path,
                                   const std::string& body, const std::string& contentType, bool logFailures) {
    mg_mgr manager;
    mg_mgr_init(&manager);

    ClientState state;
    state.requestBody = body;
    state.method = method;
    state.path = path;
    state.host = host + ":" + std::to_string(port);
    state.contentType = contentType.empty() ? "application/octet-stream" : contentType;

    const std::string url = "http://" + host + ":" + std::to_string(port) + path;
    mg_connection* connection = mg_http_connect(&manager, url.c_str(), clientHandler, &state);
    if (connection == nullptr) {
        if (logFailures) {
            std::printf("%s ERROR: can't create HTTP connection to %s\n", ON_SEND_HTTP_REQUEST, url.c_str());
        }
        mg_mgr_free(&manager);
        return {};
    }
    connection->fn_data = &state;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!state.done && std::chrono::steady_clock::now() < deadline) {
        mg_mgr_poll(&manager, 5);
    }
    mg_mgr_free(&manager);

    if ((!state.done || state.failed) && logFailures) {
        std::printf("%s ERROR: request failed/timeout: %s %s\n",
                     ON_SEND_HTTP_REQUEST, method.c_str(), url.c_str());
        return {};
    }
    return {.status = state.status, .body = std::move(state.responseBody)};
}
