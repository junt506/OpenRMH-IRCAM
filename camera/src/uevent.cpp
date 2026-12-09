// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors

#include "ircam/camera/uevent.h"

#include <cerrno>
#include <cstring>
#include <string_view>

#include <linux/netlink.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

namespace ircam::cam {

std::optional<Uevent> parseUevent(std::span<const char> message) {
    std::string_view all(message.data(), message.size());
    if (all.rfind("libudev", 0) == 0) return std::nullopt;
    const std::size_t headerEnd = all.find('\0');
    const std::string_view header = all.substr(0, headerEnd);
    const std::size_t at = header.find('@');
    if (at == std::string_view::npos || at == 0 || at + 1 >= header.size()) return std::nullopt;
    Uevent e;
    e.action = std::string(header.substr(0, at));
    e.devpath = std::string(header.substr(at + 1));
    std::size_t pos = headerEnd == std::string_view::npos ? all.size() : headerEnd + 1;
    while (pos < all.size()) {
        std::size_t end = all.find('\0', pos);
        if (end == std::string_view::npos) end = all.size();
        const std::string_view kv = all.substr(pos, end - pos);
        const std::size_t eq = kv.find('=');
        if (eq != std::string_view::npos && eq > 0) e.vars.emplace(std::string(kv.substr(0, eq)), std::string(kv.substr(eq + 1)));
        pos = end + 1;
    }
    if (const auto it = e.vars.find("SUBSYSTEM"); it != e.vars.end()) e.subsystem = it->second;
    if (const auto it = e.vars.find("ACTION"); it != e.vars.end() && it->second != e.action) return std::nullopt;
    return e;
}

UeventMonitor::~UeventMonitor() { stop(); }

bool UeventMonitor::start(std::function<void(const Uevent&)> onEvent, std::string* error) {
    if (thread_.joinable()) return true;
    socket_ = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
    if (socket_ < 0) {
        if (error) *error = std::string("netlink socket: ") + std::strerror(errno);
        return false;
    }
    sockaddr_nl addr{};
    addr.nl_family = AF_NETLINK;
    addr.nl_groups = 1;  // kernel uevents
    if (bind(socket_, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) {
        if (error) *error = std::string("netlink bind: ") + std::strerror(errno);
        stop();
        return false;
    }
    wakeFd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (wakeFd_ < 0) {
        if (error) *error = std::string("eventfd: ") + std::strerror(errno);
        stop();
        return false;
    }
    thread_ = std::thread([this, cb = std::move(onEvent)] {
        char buf[8192];
        for (;;) {
            pollfd fds[2] = {{socket_, POLLIN, 0}, {wakeFd_, POLLIN, 0}};
            if (poll(fds, 2, -1) < 0) {
                if (errno == EINTR) continue;
                return;
            }
            if (fds[1].revents & POLLIN) return;
            if (!(fds[0].revents & POLLIN)) continue;
            const ssize_t n = recv(socket_, buf, sizeof buf, 0);
            if (n <= 0) continue;
            if (const auto e = parseUevent({buf, static_cast<std::size_t>(n)})) cb(*e);
        }
    });
    return true;
}

void UeventMonitor::stop() {
    if (thread_.joinable()) {
        const std::uint64_t one = 1;
        (void)!write(wakeFd_, &one, sizeof one);
        thread_.join();
    }
    if (wakeFd_ >= 0) close(wakeFd_);
    if (socket_ >= 0) close(socket_);
    wakeFd_ = socket_ = -1;
}

}  // namespace ircam::cam
