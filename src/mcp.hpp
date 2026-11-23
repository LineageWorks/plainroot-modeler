#pragma once

#include "proposals.hpp"

#include <functional>

namespace plainroot::modeler {

inline constexpr std::size_t maximum_mcp_message = 64 * 1024;
using ToolEndpoint = std::function<std::string(std::string_view)>;

// Each stdio client has its own protocol session. The native window handles
// only the published tools, with no transport access to proposal decisions.
class McpSession {
public:
  std::string message(std::string_view input, const ToolEndpoint &endpoint);

private:
  enum class State { new_session, initializing, ready };
  State state_{State::new_session};
};

std::string model_tool(std::string_view input, const Document &document,
                       Proposals &proposals);

} // namespace plainroot::modeler
