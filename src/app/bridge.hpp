#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "protocol/session.hpp"

namespace pokebot::app {

    class Bridge {
    public:
        using Reply = std::function<void(const std::string& call, int status, const std::string& result)>;

        Bridge(protocol::Session& session, Reply reply);
        ~Bridge();

        Bridge(const Bridge&) = delete;
        Bridge& operator=(const Bridge&) = delete;

        void request(const std::string& call, const std::string& arguments);
        void close();

    private:
        struct Call {
            std::string id;
            protocol::Json request;
        };

        void work();

        protocol::Session& session_;
        Reply reply_;
        std::mutex mutex_;
        std::condition_variable waiting_;
        std::deque<Call> calls_;
        bool closing_ = false;
        std::atomic<bool> finished_{false};
        std::thread worker_;
    };

    std::string json_text(const protocol::Json& value);

} // namespace pokebot::app
