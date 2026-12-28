#include "problems.hpp"

namespace gf {

std::string describeStatus(long status) {
    const std::string number = " (" + std::to_string(status) + ")";
    switch (status) {
        case 401: return "The server does not know this account" + number;
        case 403: return "The server does not allow this" + number;
        case 404: return "The server does not have this" + number;
        case 408: case 504: return "The server took too long" + number;
        case 429: return "Too many requests, wait a little" + number;
        case 502: case 503: return "The server is not available" + number;
    }
    if (status >= 500) return "The server has a problem" + number;
    if (status >= 400) return "The server refused this" + number;
    return UNEXPECTED_ANSWER + number;
}

std::string describeFailedAction(const std::string& action) {
    if (action == "create-room") return "Could not open the room";
    if (action == "join-room") return "Could not enter the room";
    if (action == "start-game") return "Could not start the battle";
    if (action == "reset-game") return "Could not start again";
    if (action == "submit-command") return "Could not play this";
    if (action == "make-entry") return "Could not sign up";
    if (action == "cancel-entry") return "Could not cancel";
    if (action == "set-tiebreak" || action == "set-room-locked" || action == "shuffle-teams") return "Could not change the room";
    if (action == "post-message") return "Could not send the message";
    if (action == "tournament:ready") return "Could not get ready";
    if (action == "tournament:again") return "Could not start a new tournament";
    return "This did not work";
}

} // namespace gf
