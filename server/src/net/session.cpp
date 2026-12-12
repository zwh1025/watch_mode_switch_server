#include "watch/session.h"

#include <utility>

namespace watch {

Session::Session(int fd, std::string peer_ip, std::uint16_t peer_port, std::uint64_t now_ms,
                 PolicyConfig policy_config)
    : fd_(fd),
      peer_ip_(std::move(peer_ip)),
      peer_port_(peer_port),
      last_active_ms_(now_ms),
      policy_(policy_config) {}

}  // namespace watch
