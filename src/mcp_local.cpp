#include "mcp_local.hpp"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <condition_variable>
#include <cstring>
#include <iostream>
#include <mutex>
#include <utility>

namespace plainroot::modeler {
namespace {

class Socket {
public:
  explicit Socket(int fd) : fd_(fd) {}
  ~Socket() {
    if (fd_ >= 0)
      close(fd_);
  }
  Socket(const Socket &) = delete;
  Socket &operator=(const Socket &) = delete;
  int get() const { return fd_; }
  int release() { return std::exchange(fd_, -1); }

private:
  int fd_;
};

bool address(std::string_view path, sockaddr_un &result) {
  if (path.empty() || path.front() != '/' ||
      path.size() >= sizeof(result.sun_path) ||
      path.find('\0') != std::string_view::npos)
    return false;
  result.sun_family = AF_UNIX;
  std::memcpy(result.sun_path, path.data(), path.size());
  return true;
}

bool same_user(int fd) {
  ucred peer{};
  socklen_t size = sizeof(peer);
  return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) == 0 &&
         size == sizeof(peer) && peer.uid == geteuid();
}

bool wait_for(int fd, short events, int timeout_ms) {
  pollfd poll_entry{fd, events, 0};
  return poll(&poll_entry, 1, timeout_ms) > 0 && (poll_entry.revents & events);
}

std::string read_packet(int fd) {
  std::array<char, maximum_mcp_message> bytes;
  const auto count = recv(fd, bytes.data(), bytes.size(), MSG_TRUNC);
  if (count <= 0 || static_cast<std::size_t>(count) > bytes.size())
    return {};
  return {bytes.data(), static_cast<std::size_t>(count)};
}

bool write_packet(int fd, std::string_view bytes) {
  return !bytes.empty() && bytes.size() <= maximum_mcp_message &&
         send(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL) ==
             static_cast<ssize_t>(bytes.size());
}

std::string call_window(std::string_view path, std::string_view message) {
  sockaddr_un target{};
  if (!address(path, target))
    return {};
  Socket client(
      socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
  if (client.get() < 0 ||
      connect(client.get(), reinterpret_cast<sockaddr *>(&target),
              sizeof(target)) != 0 ||
      !same_user(client.get()) || !write_packet(client.get(), message) ||
      !wait_for(client.get(), POLLIN, 5000))
    return {};
  return read_packet(client.get());
}

struct Task {
  std::string request;
  ToolEndpoint handler;
  std::mutex mutex;
  std::condition_variable_any changed;
  std::optional<std::string> response;

  static void process(void *data) {
    const auto task = *static_cast<std::shared_ptr<Task> *>(data);
    std::string result;
    try {
      result = task->handler(task->request);
    } catch (...) {
      // A failed handler delivers a transport error to the connected client.
    }
    {
      std::lock_guard lock(task->mutex);
      task->response.emplace(std::move(result));
    }
    task->changed.notify_all();
  }

  static void destroy(void *data) {
    delete static_cast<std::shared_ptr<Task> *>(data);
  }
};

} // namespace

LocalMcp::LocalMcp(std::string path, plainroot_toolkit_application *application,
                   ToolEndpoint handler)
    : path_(std::move(path)) {
  sockaddr_un target{};
  if (!address(path_, target))
    return;
  Socket server(
      socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
  if (server.get() < 0 ||
      bind(server.get(), reinterpret_cast<sockaddr *>(&target),
           sizeof(target)) != 0)
    return;
  struct stat identity{};
  if (lstat(path_.c_str(), &identity) != 0 || !S_ISSOCK(identity.st_mode))
    return;
  device_ = identity.st_dev;
  inode_ = identity.st_ino;
  if (chmod(path_.c_str(), S_IRUSR | S_IWUSR) != 0 ||
      listen(server.get(), 8) != 0)
    return;
  descriptor_ = server.release();
  try {
    worker_ = std::jthread(
        [this, application, handler = std::move(handler)](
            std::stop_token stop) { run(stop, application, handler); });
  } catch (...) {
    close(std::exchange(descriptor_, -1));
  }
}

LocalMcp::~LocalMcp() {
  if (worker_.joinable()) {
    worker_.request_stop();
    worker_.join();
  }
  if (descriptor_ >= 0)
    close(descriptor_);
  struct stat identity{};
  if (inode_ != 0 && lstat(path_.c_str(), &identity) == 0 &&
      identity.st_dev == device_ && identity.st_ino == inode_)
    unlink(path_.c_str());
}

void LocalMcp::run(std::stop_token stop,
                   plainroot_toolkit_application *application,
                   const ToolEndpoint &handler) {
  using namespace std::chrono_literals;
  while (!stop.stop_requested()) {
    if (!wait_for(descriptor_, POLLIN, 100))
      continue;
    Socket peer(
        accept4(descriptor_, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
    if (peer.get() < 0 || !same_user(peer.get()) ||
        !wait_for(peer.get(), POLLIN, 250))
      continue;
    auto request = read_packet(peer.get());
    if (request.empty())
      continue;
    try {
      const auto task = std::make_shared<Task>();
      task->request = std::move(request);
      task->handler = handler;
      auto payload = std::make_unique<std::shared_ptr<Task>>(task);
      if (plainroot_toolkit_application_post_v1(application, Task::process,
                                                payload.get(), Task::destroy) !=
          PLAINROOT_TOOLKIT_RESULT_OK)
        continue;
      (void)payload.release();
      std::unique_lock lock(task->mutex);
      if (task->changed.wait_for(lock, stop, 4s,
                                 [&] { return task->response.has_value(); }))
        write_packet(peer.get(), *task->response);
    } catch (...) {
      // Drop this request to keep the native UI available.
    }
  }
}

int mcp_stdio(std::string_view socket_path) {
  sockaddr_un target{};
  if (!address(socket_path, target))
    return 2;
  McpSession session;
  std::string message;
  bool oversized = false;
  for (int byte; (byte = std::cin.get()) != EOF;) {
    if (byte != '\n') {
      if (message.size() < maximum_mcp_message)
        message.push_back(static_cast<char>(byte));
      else
        oversized = true;
      continue;
    }
    const auto response =
        session.message(oversized ? std::string_view{} : message,
                        [socket_path](std::string_view request) {
                          return call_window(socket_path, request);
                        });
    if (!response.empty())
      std::cout << response << '\n' << std::flush;
    message.clear();
    oversized = false;
  }
  return std::cin.bad() || std::cout.bad() ? 1 : 0;
}

} // namespace plainroot::modeler
