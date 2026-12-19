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
std::int64_t nowMs() {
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

Rpc::Rpc(const std::vector<std::string>& args, int timeoutMs) : m_timeoutMs(std::max(1, timeoutMs)) {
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
    m_pid = child;
    m_fd = sockets[0];
    m_err = errors[0];
    fcntl(m_fd, F_SETFL, fcntl(m_fd, F_GETFL) | O_NONBLOCK);
}

Rpc::~Rpc() {
    stop();
}

void Rpc::stop() noexcept {
    if (m_fd >= 0) {
        close(m_fd);
        m_fd = -1;
    }
    if (m_err >= 0) {
        close(m_err);
        m_err = -1;
    }
    if (m_pid > 0) {
        int status;
        if (waitpid(m_pid, &status, WNOHANG) == 0) {
            kill(m_pid, SIGKILL);
            while (waitpid(m_pid, &status, 0) < 0 && errno == EINTR) {
            }
        }
        m_pid = -1;
    }
}

void Rpc::fail(const std::string& message) {
    stop();
    throw std::runtime_error(message + (m_diagnostics.empty() ? "" : ": " + m_diagnostics));
}

void Rpc::send(const char* data, std::size_t size) {
    const auto deadline = nowMs() + m_timeoutMs;
    while (size) {
        if (m_fd < 0) {
            fail("Neovim disconnected");
        }
        const auto written = ::send(m_fd, data, size, MSG_NOSIGNAL);
        if (written > 0) {
            data += written;
            size -= static_cast<std::size_t>(written);
        } else if (written < 0 && errno == EINTR) {
            continue;
        } else if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (nowMs() >= deadline) {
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
        m_responses.insert_or_assign(id, msgpack::clone(message));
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

bool Rpc::pump(int waitMs) {
    if (m_fd < 0) {
        fail("Neovim disconnected");
    }
    pollfd fds[]{{m_fd, POLLIN, 0}, {m_err, POLLIN, 0}};
    int ready;
    do {
        ready = ::poll(fds, 2, std::max(0, waitMs));
    } while (ready < 0 && errno == EINTR);
    if (ready < 0) {
        fail("Neovim poll failed");
    }
    bool changed = false;
    char errors[4096];
    for (int n = 0; n < 16 && m_err >= 0; ++n) {
        const auto got = read(m_err, errors, sizeof errors);
        if (got <= 0) {
            break;
        }
        m_diagnostics.append(errors, static_cast<std::size_t>(got));
        if (m_diagnostics.size() > 4096) {
            m_diagnostics.erase(0, m_diagnostics.size() - 4096);
        }
    }
    for (int n = 0; n < 64; ++n) {
        m_unpacker.reserve_buffer(65536);
        const auto got = read(m_fd, m_unpacker.buffer(), 65536);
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
            if (!m_responses.empty()) {
                break;
            }
            fail("Neovim exited");
        }
        m_unpacker.buffer_consumed(static_cast<std::size_t>(got));
        try {
            msgpack::object_handle message;
            while (m_unpacker.next(message)) {
                receive(message.get());
                changed = true;
            }
            if (m_unpacker.message_size() > 64 * 1024 * 1024) {
                fail("Neovim message too large");
            }
        } catch (const std::exception& e) {
            fail(e.what());
        }
    }
    return changed;
}

msgpack::object_handle Rpc::wait(unsigned id) {
    const auto deadline = nowMs() + m_timeoutMs;
    while (!m_responses.contains(id)) {
        const auto remaining = deadline - nowMs();
        if (remaining <= 0) {
            fail("Neovim request timed out");
        }
        pump(static_cast<int>(remaining));
    }
    auto response = std::move(m_responses.at(id));
    m_responses.erase(id);
    const auto& error = at(response.get(), 2);
    if (!error.is_nil()) {
        const auto text = error.type == msgpack::type::ARRAY ? string(at(error, 1)) : string(error);
        throw std::runtime_error(text);
    }
    return msgpack::clone(at(response.get(), 3));
}

} // namespace kr::ui::neovim
