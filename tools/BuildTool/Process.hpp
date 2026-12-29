#pragma once
#include <string>
#include <vector>

namespace ubt {
struct ProcessResult { int code = -1; std::string output; double seconds = 0; bool timedOut = false; };
/** @brief Quote one argument using the rules of CommandLineToArgvW. */
std::string QuoteArgument(const std::string& argument);
std::string JoinCommand(const std::vector<std::string>& arguments);
/**
 * @brief Start a process and collect stdout and stderr together.
 * Children belong to a job object, so nothing keeps compiling after the build tool is closed.
 * @param folder Working directory, or empty for the current one.
 * @param inherit Write directly to this console instead of collecting output.
 */
ProcessResult RunProcess(const std::vector<std::string>& arguments, const std::string& folder = {}, bool inherit = false, unsigned timeoutSeconds = 0);
/** @brief Full path of a program found through PATH, or an empty string. */
std::string FindProgram(const std::string& name);
/** @brief Find g++, nasm and windres even when the user has not configured PATH. */
void AddKnownToolFolders(const std::vector<std::string>& folders);
}
