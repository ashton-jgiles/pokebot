#pragma once

#include <istream>
#include <ostream>
#include <string>

#include "protocol/session.hpp"

namespace pokebot::protocol {

    std::string line(const Json& message);
    Session::Send line_writer(std::ostream& out);
    void serve(std::istream& in, std::ostream& out, Session& session);

} // namespace pokebot::protocol
