#include "protocol/serve.hpp"

namespace pokebot::protocol {

    std::string line(const Json& message) {
        return message.dump(-1, ' ', false, Json::error_handler_t::replace);
    }

    Session::Send line_writer(std::ostream& out) {
        return [&out](const Json& message) {
            out << line(message) << std::endl;
        };
    }

    void serve(std::istream& in, std::ostream& out, Session& session) {
        std::string text;
        while (std::getline(in, text)) {
            if (text.find_first_not_of(" \t\r") == std::string::npos) {
                continue;
            }
            const Json request = Json::parse(text, nullptr, false);
            const Json reply = request.is_discarded() ? Json{{"id", nullptr}, {"ok", false}, {"error", "a request is one JSON object on one line"}}
                                                      : session.handle(request);
            out << line(reply) << std::endl;
        }
    }

} // namespace pokebot::protocol
