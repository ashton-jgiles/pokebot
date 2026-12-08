#include "app/bridge.hpp"

#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

namespace pokebot::app {

    namespace {

        protocol::Json one_request(const std::string& arguments) {
            const protocol::Json parsed = protocol::Json::parse(arguments);
            if (!parsed.is_array() || parsed.size() != 1) {
                throw std::invalid_argument("not one request");
            }
            return parsed[0];
        }

        bool is_stop(const protocol::Json& request) {
            return request.is_object() && request.contains("type") && request.at("type") == "stop";
        }

    } // namespace

    std::string json_text(const protocol::Json& value) {
        return value.dump(-1, ' ', false, protocol::Json::error_handler_t::replace);
    }

    Bridge::Bridge(protocol::Session& session, Reply reply) : session_(session), reply_(std::move(reply)) {
        worker_ = std::thread(&Bridge::work, this);
    }

    Bridge::~Bridge() {
        close();
    }

    void Bridge::request(const std::string& call, const std::string& arguments) {
        protocol::Json request;
        try {
            request = one_request(arguments);
        } catch (const std::exception&) {
            reply_(call, 1, json_text("pokebot takes one request, a JSON object"));
            return;
        }
        if (is_stop(request)) {
            session_.stop();
            const protocol::Json id = request.contains("id") ? request.at("id") : protocol::Json(nullptr);
            reply_(call, 0, json_text(protocol::Json{{"id", id}, {"ok", true}}));
            return;
        }
        {
            const std::lock_guard lock(mutex_);
            if (closing_) {
                return;
            }
            calls_.push_back(Call{call, std::move(request)});
        }
        waiting_.notify_one();
    }

    void Bridge::close() {
        {
            const std::lock_guard lock(mutex_);
            closing_ = true;
            calls_.clear();
        }
        waiting_.notify_all();
        if (!worker_.joinable()) {
            return;
        }
        while (!finished_) {
            session_.stop();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        worker_.join();
    }

    void Bridge::work() {
        while (true) {
            Call next;
            {
                std::unique_lock lock(mutex_);
                waiting_.wait(lock, [this] { return closing_ || !calls_.empty(); });
                if (closing_) {
                    break;
                }
                next = std::move(calls_.front());
                calls_.pop_front();
            }
            reply_(next.id, 0, json_text(session_.handle(next.request)));
        }
        finished_ = true;
    }

} // namespace pokebot::app
