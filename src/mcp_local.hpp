#pragma once

#include "mcp.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <thread>

namespace plainroot::modeler {

class LocalMcp {
public:
  LocalMcp(std::string socket_path, plainroot_toolkit_application *application,
           ToolEndpoint handler);
  ~LocalMcp();

  LocalMcp(const LocalMcp &) = delete;
  LocalMcp &operator=(const LocalMcp &) = delete;
  bool ready() const { return descriptor_ >= 0; }

private:
  void run(std::stop_token stop, plainroot_toolkit_application *application,
           const ToolEndpoint &handler);

  std::string path_;
  int descriptor_{-1};
  std::uintmax_t device_{};
  std::uintmax_t inode_{};
  std::jthread worker_;
};

int mcp_stdio(std::string_view socket_path);

} // namespace plainroot::modeler
