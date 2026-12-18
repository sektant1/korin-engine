#include "rpc.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace kr::ui::neovim {
namespace {
std::int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

const msgpack::object& at(const msgpack::object& object, std::size_t i) {
    if (object.type != msgpack::type::ARRAY || i >= object.via.array.size) {
        throw std::runtime_error("invalid Neovim RPC array");
    }
    return object.via.array.ptr[i];
}

int integer(const msgpack::object& object) {
    if (object.type == msgpack::type::EXT) {
        auto decoded = msgpack::unpack(object.via.ext.data(), object.via.ext.size);
        return decoded.get().as<int>();
    }
    return object.as<int>();
}

std::string string(const msgpack::object& object) {
    return object.as<std::string>();
}

const msgpack::object* field(const msgpack::object& object, std::string_view name) {
    if (object.type != msgpack::type::MAP) {
        return nullptr;
    }
    for (unsigned i = 0; i < object.via.map.size; ++i) {
        const auto& item = object.via.map.ptr[i];
        if (item.key.type == msgpack::type::STR && string(item.key) == name) {
            return &item.val;
        }
    }
    return nullptr;
}

Rpc::Rpc(const std::vector<std::string>& args, int timeout_ms) : timeout_ms_(std::max(1, timeout_ms)) {
    if (args.empty()) {
        throw std::runtime_error("empty Neovim executable");
    }
    int sockets[2], errors[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) < 0) {
        throw std::runtime_error("cannot create Neovim socket");
    }
    if (pipe2(errors, O_CLOEXEC | O_NONBLOCK) < 0) {
        close(sockets[0]);
        close(sockets[1]);
        throw std::runtime_error("cannot create Neovim stderr pipe");
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, sockets[1], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&actions, sockets[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, errors[1], STDERR_FILENO);
    std::vector<char*> argv;
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);
    pid_t child;
    const int result = posix_spawnp(&child, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(sockets[1]);
    close(errors[1]);
    if (result != 0) {
        close(sockets[0]);
        close(errors[0]);
        throw std::runtime_error("cannot start Neovim: " + std::string(std::strerror(result)));
    }
    pid_ = child;
    fd_ = sockets[0];
    err_ = errors[0];
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
}

Rpc::~Rpc() {
    stop();
}

void Rpc::stop() noexcept {
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
    if (err_ >= 0) {
        close(err_);
        err_ = -1;
    }
    if (pid_ > 0) {
        int status;
        if (waitpid(pid_, &status, WNOHANG) == 0) {
            kill(pid_, SIGKILL);
            while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {
            }
        }
        pid_ = -1;
    }
}

void Rpc::fail(const std::string& message) {
    stop();
    throw std::runtime_error(message + (diagnostics_.empty() ? "" : ": " + diagnostics_));
}

void Rpc::send(const char* data, std::size_t size) {
    const auto deadline = now_ms() + timeout_ms_;
    while (size) {
        if (fd_ < 0) {
            fail("Neovim disconnected");
        }
        const auto written = ::send(fd_, data, size, MSG_NOSIGNAL);
        if (written > 0) {
            data += written;
            size -= static_cast<std::size_t>(written);
        } else if (written < 0 && errno == EINTR) {
            continue;
        } else if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (now_ms() >= deadline) {
                fail("Neovim write timed out");
            }
            pump(1);
        } else {
            fail("Neovim write failed");
        }
    }
}

void Rpc::receive(const msgpack::object& message) {
    const int kind = integer(at(message, 0));
    if (kind == 1) {
        const auto id = at(message, 1).as<unsigned>();
        responses_.insert_or_assign(id, msgpack::clone(message));
    } else if (kind == 2) {
        if (notification) {
            notification(string(at(message, 1)), at(message, 2));
        }
    } else if (kind == 0) {
        msgpack::sbuffer response;
        msgpack::pack(response,
                      std::make_tuple(1,
                                      integer(at(message, 1)),
                                      std::make_tuple(0, "host RPC requests are unsupported"),
                                      msgpack::type::nil_t{}));
        send(response.data(), response.size());
    } else {
        fail("invalid Neovim RPC message");
    }
}

bool Rpc::pump(int wait_ms) {
    if (fd_ < 0) {
        fail("Neovim disconnected");
    }
    pollfd fds[]{{fd_, POLLIN, 0}, {err_, POLLIN, 0}};
    int ready;
    do {
        ready = ::poll(fds, 2, std::max(0, wait_ms));
    } while (ready < 0 && errno == EINTR);
    if (ready < 0) {
        fail("Neovim poll failed");
    }
    bool changed = false;
    char errors[4096];
    for (int n = 0; n < 16 && err_ >= 0; ++n) {
        const auto got = read(err_, errors, sizeof errors);
        if (got <= 0) {
            break;
        }
        diagnostics_.append(errors, static_cast<std::size_t>(got));
        if (diagnostics_.size() > 4096) {
            diagnostics_.erase(0, diagnostics_.size() - 4096);
        }
    }
    for (int n = 0; n < 64; ++n) {
        unpacker_.reserve_buffer(65536);
        const auto got = read(fd_, unpacker_.buffer(), 65536);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            fail("Neovim read failed");
        }
        if (got == 0) {
            if (!responses_.empty()) {
                break;
            }
            fail("Neovim exited");
        }
        unpacker_.buffer_consumed(static_cast<std::size_t>(got));
        try {
            msgpack::object_handle message;
            while (unpacker_.next(message)) {
                receive(message.get());
                changed = true;
            }
            if (unpacker_.message_size() > 64 * 1024 * 1024) {
                fail("Neovim message too large");
            }
        } catch (const std::exception& e) {
            fail(e.what());
        }
    }
    return changed;
}

msgpack::object_handle Rpc::wait(unsigned id) {
    const auto deadline = now_ms() + timeout_ms_;
    while (!responses_.contains(id)) {
        const auto remaining = deadline - now_ms();
        if (remaining <= 0) {
            fail("Neovim request timed out");
        }
        pump(static_cast<int>(remaining));
    }
    auto response = std::move(responses_.at(id));
    responses_.erase(id);
    const auto& error = at(response.get(), 2);
    if (!error.is_nil()) {
        const auto text = error.type == msgpack::type::ARRAY ? string(at(error, 1)) : string(error);
        throw std::runtime_error(text);
    }
    return msgpack::clone(at(response.get(), 3));
}

} // namespace kr::ui::neovim
