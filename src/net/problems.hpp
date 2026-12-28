#pragma once

#include <string>

namespace gf {

// What the player reads when something went wrong

/** Of an answer without success. The number stays, for whoever runs the server. */
std::string describeStatus(long status);

/** What did not work, as a request to the server. */
std::string describeFailedAction(const std::string& action);

inline const char* const UNEXPECTED_ANSWER = "The server sent an unexpected answer";

} // namespace gf
