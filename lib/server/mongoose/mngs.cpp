#include "mngs.h"

#include <chrono>
#include <arpa/inet.h>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <mongoose.h>


namespace {
    std::thread                 serverThread;
    std::vector<HTTPRoute>      httpRoutes;
    std::vector<WebSocketRoute> webSocketRoutes;
    std::mutex                  serverMutex;
    std::condition_variable     serverStartedCondition;
    bool                        serverStarted = false;
    bool                        serverStartFailed = false;
    bool                        serverStopRequested = false;

    bool sameMethod(HTTP_METHOD method, const mg_str& actualMethod) {
        const char* expected = nullptr;

        switch (method) {
            case HTTP_METHOD::GET:     expected = "GET"; break;
            case HTTP_METHOD::POST:    expected = "POST"; break;
            case HTTP_METHOD::PUT:     expected = "PUT"; break;
            case HTTP_METHOD::DELETE:  expected = "DELETE"; break;
            case HTTP_METHOD::PATCH:   expected = "PATCH"; break;
            case HTTP_METHOD::OPTIONS: expected = "OPTIONS"; break;
            case HTTP_METHOD::HEAD:    expected = "HEAD"; break;
        }

        return expected != nullptr && mg_strcmp(actualMethod, mg_str(expected)) == 0;
    }

    // a route belongs to one server run: it is registered before startServer() and cleared after the server stops
    void clearRoutes() {
        httpRoutes.clear();
        webSocketRoutes.clear();
    }

    bool httpRouteRegistered(HTTP_METHOD method, const std::string& route, bool prefix) {
        for (const HTTPRoute& registered : httpRoutes) {
            if (registered.method == method && registered.route == route && registered.prefix_ == prefix) { return true; }
        }
        return false;
    }

    bool webSocketRouteRegistered(const std::string& route) {
        for (const WebSocketRoute& registered : webSocketRoutes) {
            if (registered.route == route) { return true; }
        }
        return false;
    }

    bool sameRoute(const mg_str& actualUri, const std::string& route) {
        return actualUri.len == route.size() && std::string(actualUri.buf, actualUri.len) == route;
    }

    bool sameRoute(const mg_str& actualUri, const HTTPRoute& route) {
        if (route.prefix_) {
            return actualUri.len >= route.route.size() &&
                std::string(actualUri.buf, route.route.size()) == route.route;
        }
        return sameRoute(actualUri, route.route);
    }

    void handleHTTP(mg_connection* connection, mg_http_message* message) {
        for (WebSocketRoute& route : webSocketRoutes) {
            if (sameRoute(message->uri, route.route)) {
                mg_ws_upgrade(connection, message, nullptr);
                connection->fn_data = &route;
                return;
            }
        }

        for (const HTTPRoute& route : httpRoutes) {
            if (!sameMethod(route.method, message->method) || !sameRoute(message->uri, route)) {
                continue;
            }

            ServerRequest request;
            request.method.assign(message->method.buf, message->method.len);
            request.uri.assign(message->uri.buf, message->uri.len);
            request.body.assign(message->body.buf, message->body.len);
            if (!connection->rem.is_ip6) {
                in_addr address{};
                std::memcpy(&address, connection->rem.addr.ip, sizeof(address));
                char peerIPv4[INET_ADDRSTRLEN]{};
                if (inet_ntop(AF_INET, &address, peerIPv4, sizeof(peerIPv4)) != nullptr) {
                    request.peerIPv4 = peerIPv4;
                }
            }

            ServerResponse response;
            route.callback(request, response);

            const std::string headers = "Content-Type: " + response.contentType + "\r\n";
            mg_http_reply(connection, response.status, headers.c_str(), "%.*s",
                          static_cast<int>(response.body.size()), response.body.data());
            return;
        }

        mg_http_reply(connection, 404, "Content-Type: text/plain\r\n", "Not found\n");
    }

    void eventHandler(mg_connection* connection, int event, void* eventData) {
        if (event == MG_EV_HTTP_MSG || event == MG_EV_WS_MSG) {
            std::lock_guard<std::mutex> lock(serverMutex);
            if (serverStopRequested) { return; }
        }
        if (event == MG_EV_HTTP_MSG) {
            handleHTTP(connection, static_cast<mg_http_message*>(eventData));
            return;
        }

        if (event == MG_EV_WS_MSG) {
            auto* route = static_cast<WebSocketRoute*>(connection->fn_data);
            if (route == nullptr) {
                return;
            }

            auto* message = static_cast<mg_ws_message*>(eventData);
            std::string request(message->data.buf, message->data.len);
            std::string response;
            route->callback(request, response);

            if (!response.empty()) {
                mg_ws_send(connection, response.data(), response.size(), WEBSOCKET_OP_TEXT);
            }
        }
    }

} // namespace

const std::string ON_START_SERVER = "[startServer()]";

bool startServer(uint32_t ipV4Host, uint16_t port) {
    std::unique_lock<std::mutex> lock(serverMutex);

    if (serverThread.joinable()) {
        fprintf(stdout, "%s ERROR: server is already running\n", ON_START_SERVER.c_str());
        return true;
    }

    const std::string host = ipV4ToString(ipV4Host);
    if (host.empty()) {
        fprintf(stdout, "%s ERROR: can't convert IPv4 address\n", ON_START_SERVER.c_str());
        return false;
    }

    serverStarted = false;
    serverStartFailed = false;
    serverStopRequested = false;

    serverThread = std::thread([host, port]() {
        printf("STARTING HTTP/WS SERVER ON %s:%d...\n", host.c_str(), port);

        mg_mgr manager;
        mg_mgr_init(&manager);
        const std::string address = "http://" + host + ":" + std::to_string(port);
        mg_connection* listener = mg_http_listen(&manager, address.c_str(), eventHandler, nullptr);
        {
            std::lock_guard<std::mutex> threadLock(serverMutex);
            serverStartFailed = listener == nullptr;
            serverStarted = listener != nullptr;
        }
        serverStartedCondition.notify_one();

        if (listener == nullptr) {
            mg_mgr_free(&manager);
            return;
        }

        while (true) {
            {
                std::lock_guard<std::mutex> threadLock(serverMutex);
                if (serverStopRequested) {
                    break;
                }
            }
            mg_mgr_poll(&manager, 1000);
        }

        // A handler can request stop while its HTTP reply is still buffered.
        // Stop accepting input, then allow already queued replies to drain.
        for (mg_connection* connection = manager.conns; connection != nullptr; connection = connection->next) {
            connection->is_full = 1;
            if (connection->is_listening) { connection->is_closing = 1; }
            connection->is_draining = 1;
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (manager.conns != nullptr && std::chrono::steady_clock::now() < deadline) {
            mg_mgr_poll(&manager, 10);
        }
        mg_mgr_free(&manager);
    });

    serverStartedCondition.wait(lock, []() {
        return serverStarted || serverStartFailed;
    });

    if (serverStartFailed) {
        std::thread failedThread = std::move(serverThread);
        clearRoutes();
        lock.unlock();
        failedThread.join();
        fprintf(stdout, "%s ERROR: can't bind to %s:%u\n", ON_START_SERVER.c_str(), host.c_str(), static_cast<unsigned>(port));
        return false;
    }

    // a wildcard address is not openable in a browser (it blocks requests to 0.0.0.0): the loopback one is printed
    if (ipV4Host == 0) {
        fprintf(stdout, "started on http://127.0.0.1:%u (listening on %s)\n", static_cast<unsigned>(port), host.c_str());
    } else {
        fprintf(stdout, "started on http://%s:%u\n", host.c_str(), static_cast<unsigned>(port));
    }
    return true;
}

void stopServer() {
    std::lock_guard<std::mutex> lock(serverMutex);
    if (!serverThread.joinable()) {
        return;
    }
    serverStopRequested = true;
}

void waitForServerStopped() {
    if (!serverThread.joinable()) {
        return;
    }
    serverThread.join();
    std::lock_guard<std::mutex> lock(serverMutex);
    serverStarted = false;
    serverStartFailed = false;
    serverStopRequested = false;
    clearRoutes();
}

const std::string ON_ADD_SERVER_HTTP_HANDLER = "[addServerHTTPHandler()]";

void addServerHTTPHandler(HTTP_METHOD method, const std::string& route, ServerHTTPHandler callback) {
    std::lock_guard<std::mutex> lock(serverMutex);
    if (serverThread.joinable()) {
        fprintf(stdout, "%s ERROR: handlers must be added before server start\n", ON_ADD_SERVER_HTTP_HANDLER.c_str());
        return;
    }
    if (httpRouteRegistered(method, route, false)) {
        fprintf(stdout, "%s ERROR: route %u %s is already registered\n", ON_ADD_SERVER_HTTP_HANDLER.c_str(),
                static_cast<unsigned int>(method), route.c_str());
        return;
    }
    httpRoutes.push_back({method, route, std::move(callback)});
    printf("added HTTP handler: %u %s\n", static_cast<unsigned int>(method), route.c_str());
}

const std::string ON_ADD_SERVER_HTTP_PREFIX_HANDLER = "[addServerHTTPPrefixHandler()]";

void addServerHTTPPrefixHandler(HTTP_METHOD method, const std::string& prefix, ServerHTTPHandler callback) {
    std::lock_guard<std::mutex> lock(serverMutex);
    if (serverThread.joinable()) {
        fprintf(stdout, "%s ERROR: handlers must be added before server start\n", ON_ADD_SERVER_HTTP_PREFIX_HANDLER.c_str());
        return;
    }
    if (httpRouteRegistered(method, prefix, true)) {
        fprintf(stdout, "%s ERROR: prefix route %u %s is already registered\n", ON_ADD_SERVER_HTTP_PREFIX_HANDLER.c_str(),
                static_cast<unsigned int>(method), prefix.c_str());
        return;
    }
    httpRoutes.push_back({method, prefix, std::move(callback), true});
    printf("added HTTP prefix handler: %u %s\n", static_cast<unsigned int>(method), prefix.c_str());
}

const std::string ON_ADD_SERVER_WEBSOCKET_HANDLER = "[addServerWebSocketHandler()]";

void addServerWebSocketHandler(const std::string& route, ServerWebSocketHandler callback) {
    std::lock_guard<std::mutex> lock(serverMutex);
    if (serverThread.joinable()) {
        fprintf(stdout, "%s ERROR: handlers must be added before server start\n", ON_ADD_SERVER_WEBSOCKET_HANDLER.c_str());
        return;
    }
    if (webSocketRouteRegistered(route)) {
        fprintf(stdout, "%s ERROR: route %s is already registered\n", ON_ADD_SERVER_WEBSOCKET_HANDLER.c_str(), route.c_str());
        return;
    }
    webSocketRoutes.push_back({route, std::move(callback)});
    printf("added WS handler: %s\n", route.c_str());
}
