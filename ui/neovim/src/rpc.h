#pragma once

#include <functional>
#include <map>
#include <msgpack.hpp>
#include <string>
#include <vector>

namespace kr::ui::neovim {

class Rpc {
  public:
    explicit Rpc(const std::vector<std::string>& argv, int timeoutMs = 1000);
    ~Rpc();
    Rpc(const Rpc&) = delete;
    Rpc& operator=(const Rpc&) = delete;
    std::function<void(std::string_view, const msgpack::object&)> notification;

    template <class Args>
    msgpack::object_handle call(std::string_view method, const Args& args) {
        msgpack::sbuffer bytes;
        const auto id = ++m_serial;
        msgpack::pack(bytes, std::make_tuple(0, id, std::string(method), args));
        send(bytes.data(), bytes.size());
        return wait(id);
    }

    bool pump(int waitMs = 0);

    bool alive() const { return m_fd >= 0; }

  private:
    void send(const char*, std::size_t);
    msgpack::object_handle wait(unsigned id);
    void receive(const msgpack::object&);
    void stop() noexcept;
    [[noreturn]] void fail(const std::string&);
    int m_fd = -1, m_err = -1, m_pid = -1, m_timeoutMs = 1000;
    unsigned m_serial = 0;
    msgpack::unpacker m_unpacker;
    std::map<unsigned, msgpack::object_handle> m_responses;
    std::string m_diagnostics;
};

const msgpack::object& at(const msgpack::object&, std::size_t);
int integer(const msgpack::object&);
std::string string(const msgpack::object&);
const msgpack::object* field(const msgpack::object&, std::string_view);

} // namespace kr::ui::neovim
