#pragma once
#include "master.hpp"
#include <curl/curl.h>
#include <memory>
#ifdef _WIN32
#include "windows_roots.hpp"
#endif

namespace sa {
struct Network {
    Network() {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            throw std::runtime_error("Could not initialize networking");
    }
    ~Network() { curl_global_cleanup(); }
};

// The game speaks SA2R4 over a byte stream. CONNECT_ONLY performs DNS, TCP
// and optional verified TLS without sending any HTTP headers. Drive the
// handshake from the frame loop so refreshing the directory never blocks it.
class Connection {
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> route{nullptr, curl_slist_free_all};
    std::unique_ptr<CURLM, decltype(&curl_multi_cleanup)> multi{curl_multi_init(), curl_multi_cleanup};
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle{curl_easy_init(), curl_easy_cleanup};
    std::string input, sending;
    bool connected = false;

    static std::string authority(const std::string &host) {
        return host.find(':') == std::string::npos ? host : "[" + host + "]";
    }
    bool fail(CURLcode code) {
        error = code == CURLE_PEER_FAILED_VERIFICATION ? "Server certificate check failed"
                                                       : curl_easy_strerror(code);
        return false;
    }
    bool poll() {
        if (connected || !error.empty())
            return connected && error.empty();
        int running = 0;
        if (curl_multi_perform(multi.get(), &running) != CURLM_OK)
            return fail(CURLE_COULDNT_CONNECT);
        if (running)
            return true;
        int left;
        auto *result = curl_multi_info_read(multi.get(), &left);
        if (!result || result->msg != CURLMSG_DONE)
            return fail(CURLE_COULDNT_CONNECT);
        if (result->data.result != CURLE_OK)
            return fail(result->data.result);
        connected = true;
        return true;
    }

  public:
    std::string output, error;
    explicit Connection(const Master &server) {
        if (!multi || !handle)
            throw std::runtime_error("Could not initialize connection");
        auto set = [&](CURLoption option, auto value) {
            if (curl_easy_setopt(handle.get(), option, value) != CURLE_OK)
                throw std::runtime_error("Could not configure connection");
        };
        const bool secure = !server.tls.empty();
        const auto target = authority(secure ? server.tls : server.ip);
        std::string url = (secure ? "https://" : "http://") + target + ":" + server.port + "/";
        set(CURLOPT_URL, url.c_str());
        set(CURLOPT_CONNECT_ONLY, 1L);
        set(CURLOPT_PROXY, "");
        set(CURLOPT_CONNECTTIMEOUT_MS, 12000L);
        set(CURLOPT_TCP_NODELAY, 1L);
        set(CURLOPT_NOSIGNAL, 1L);
        set(CURLOPT_SSL_ENABLE_ALPN, 0L);
        if (secure) {
            set(CURLOPT_SSL_VERIFYPEER, 1L);
            set(CURLOPT_SSL_VERIFYHOST, 2L);
#ifdef _WIN32
            curl_blob roots{caBundle, sizeof(caBundle) - 1, CURL_BLOB_NOCOPY};
            set(CURLOPT_CAINFO_BLOB, &roots);
            set(CURLOPT_SSL_OPTIONS, long(CURLSSLOPT_NATIVE_CA));
#endif
            // A dedicated IP changes the dial address only. Send SNI and
            // check the certificate against tls_name, even for numeric IPs.
            if (server.ip != server.tls) {
                auto entry = "::" + authority(server.ip) + ":" + server.port;
                route.reset(curl_slist_append(nullptr, entry.c_str()));
                if (!route)
                    throw std::bad_alloc();
                set(CURLOPT_CONNECT_TO, route.get());
            }
        }
        if (curl_multi_add_handle(multi.get(), handle.get()) != CURLM_OK)
            throw std::runtime_error("Could not start connection");
    }
    ~Connection() { curl_multi_remove_handle(multi.get(), handle.get()); }

    bool flush() {
        if (output.size() + sending.size() > 131072 || !poll())
            return false;
        if (!connected)
            return true;
        // Retain the same buffer on a TLS write retry while new inputs queue.
        if (sending.empty())
            sending.swap(output);
        if (sending.empty())
            return true;
        size_t n = 0;
        auto rc = curl_easy_send(handle.get(), sending.data(), sending.size(), &n);
        if (rc == CURLE_AGAIN)
            return true;
        if (rc != CURLE_OK)
            return fail(rc);
        sending.erase(0, n);
        return true;
    }

    template <class Callback> bool receive(size_t maxLine, Callback parse) {
        if (!poll())
            return false;
        if (!connected)
            return true;
        char buffer[16384];
        size_t n = 0;
        auto rc = curl_easy_recv(handle.get(), buffer, sizeof buffer, &n);
        if (rc == CURLE_AGAIN)
            return true;
        if (rc != CURLE_OK)
            return fail(rc);
        if (!n)
            return false;
        input.append(buffer, n);
        size_t start = 0, end;
        while ((end = input.find('\n', start)) != std::string::npos) {
            if (end - start > maxLine || !parse(input.substr(start, end - start)))
                return false;
            start = end + 1;
        }
        input.erase(0, start);
        return input.size() <= maxLine;
    }
};
} // namespace sa
