#pragma once

#include <functional>
#include <map>
#include <msgpack.hpp>
#include <string>
#include <vector>

namespace kr::ui::neovim {

class Rpc {
  public:
    explicit Rpc(const std::vector<std::string>& argv, int timeout_ms = 1000);
    ~Rpc();
    Rpc(const Rpc&) = delete;
    Rpc& operator=(const Rpc&) = delete;
    std::function<void(std::string_view, const msgpack::object&)> notification;

    template <class Args>
    msgpack::object_handle call(std::string_view method, const Args& args) {
        msgpack::sbuffer bytes;
        const auto id = ++serial_;
        msgpack::pack(bytes, std::make_tuple(0, id, std::string(method), args));
        send(bytes.data(), bytes.size());
        return wait(id);
    }

    bool pump(int wait_ms = 0);

    bool alive() const { return fd_ >= 0; }

  private:
    void send(const char*, std::size_t);
    msgpack::object_handle wait(unsigned id);
    void receive(const msgpack::object&);
    void stop() noexcept;
    [[noreturn]] void fail(const std::string&);
    int fd_ = -1, err_ = -1, pid_ = -1, timeout_ms_ = 1000;
    unsigned serial_ = 0;
    msgpack::unpacker unpacker_;
    std::map<unsigned, msgpack::object_handle> responses_;
    std::string diagnostics_;
};

const msgpack::object& at(const msgpack::object&, std::size_t);
int integer(const msgpack::object&);
std::string string(const msgpack::object&);
const msgpack::object* field(const msgpack::object&, std::string_view);

} // namespace kr::ui::neovim
