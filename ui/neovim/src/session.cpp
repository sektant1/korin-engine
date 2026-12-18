#include "korin/ui/neovim/session.h"

#include "korin/ui/key_notation.h"

#include <algorithm>

#include "config.h"
#include "grid.h"

namespace kr::ui::neovim {

struct Session::Impl : std::enable_shared_from_this<Impl> {
    struct View : TextBuffer {
        std::weak_ptr<Impl> owner;
        int window = 0;
        TextState value;
        int cols = 0, rows = 0;

        const TextState& state() const override { return value; }

        template <class Fn>
        CommandResult run(Fn fn) {
            auto session = owner.lock();
            if (!session || !session->views.contains(window) || !session->rpc.alive()) {
                return {false, "Neovim text view is closed"};
            }
            try {
                fn(*session);
                session->sync();
                return {};
            } catch (const std::exception& e) {
                return {false, e.what()};
            }
        }

        CommandResult key(const KeyEvent& key) override {
            return run([&](Impl& s) {
                std::string text = key_notation(key);
                if (text == "<") {
                    text = "<LT>";
                }
                while (!text.empty()) {
                    auto accepted = s.rpc.call("nvim_input", std::tuple{text});
                    const auto n = accepted.get().as<std::size_t>();
                    if (n == 0 || n > text.size()) {
                        throw std::runtime_error("Neovim input queue is full");
                    }
                    text.erase(0, n);
                }
                s.update_mode();
            });
        }

        CommandResult resize(int width, int height) override {
            width = std::max(1, width);
            height = std::max(1, height);
            if (width == cols && height == rows) {
                return {};
            }
            return run([&](Impl& s) {
                s.lua("local w,c,r=...; vim.api.nvim_win_set_config(w,{width=c,height=r})",
                      std::tuple{window, width, height});
                cols = width;
                rows = height;
            });
        }

        CommandResult edit(std::string_view path, bool force) override {
            return run([&](Impl& s) {
                s.lua(R"lua(
local w,path,force=...
local buf=vim.api.nvim_win_get_buf(w)
local count=0
for other,_ in pairs(korin_ui.views) do
  if vim.api.nvim_win_is_valid(other) and vim.api.nvim_win_get_buf(other)==buf then count=count+1 end
end
if vim.bo[buf].modified and count<=1 and not force then error('E37: No write since last change') end
vim.api.nvim_win_call(w,function()
  vim.cmd('edit' .. (force and '!' or '') .. ' ' .. vim.fn.fnameescape(path))
end)
korin_ui.snapshot()
)lua",
                      std::tuple{window, std::string(path), force});
            });
        }

        CommandResult write(std::string_view path, bool force) override {
            return run([&](Impl& s) {
                s.lua(R"lua(
local w,path,force=...
vim.api.nvim_win_call(w,function()
  local command=path=='' and 'write' or 'saveas'
  vim.cmd(command .. (force and '!' or '') .. (path=='' and '' or ' '..vim.fn.fnameescape(path)))
end)
korin_ui.snapshot()
)lua",
                      std::tuple{window, std::string(path), force});
            });
        }

        CommandResult command(std::string_view line) override {
            return run([&](Impl& s) {
                s.lua("local w,line=...; vim.api.nvim_win_call(w,function() vim.cmd(line) end); "
                      "korin_ui.snapshot()",
                      std::tuple{window, std::string(line)});
            });
        }
    };

    Rpc rpc;
    Redraw redraw;
    std::map<int, std::weak_ptr<View>> views;

    // The view behind `buffer` when this session made it, else null. Finds it by address
    // instead of dynamic_cast: Korin builds without RTTI.
    std::shared_ptr<View> find(const TextBuffer& buffer) const {
        for (const auto& [win, weak] : views) {
            if (auto view = weak.lock(); view && view.get() == &buffer) {
                return view;
            }
        }
        return nullptr;
    }

    std::map<int, TextState> metadata;
    Mode mode = Mode::normal;
    bool pending = false;
    int focused = 0;
    std::uint64_t revision = 0;

    template <class Args>
    msgpack::object_handle lua(const std::string& code, const Args& args) {
        return rpc.call("nvim_exec_lua", std::tuple{code, args});
    }

    explicit Impl(const SessionOptions& options)
        : rpc({options.executable,
               "--embed",
               "--clean",
               "-u",
               "NONE",
               "-i",
               "NONE",
               "--noplugin",
               "--cmd",
               "set shortmess+=I"},
              options.timeout_ms),
          redraw(options.palette) {
        rpc.notification = [this](std::string_view name, const msgpack::object& args) {
            if (name == "redraw") {
                redraw.batch(args);
            } else if (name == "korin_ui_state") {
                auto& state = metadata[integer(at(args, 0))];
                state.document = integer(at(args, 1));
                state.path = string(at(args, 2));
                state.modified = at(args, 3).as<bool>();
                state.line = integer(at(args, 4));
                state.column = integer(at(args, 5));
                ++revision;
            }
        };
        auto info = rpc.call("nvim_get_api_info", std::tuple{});
        const int channel = integer(at(info.get(), 0));
        const auto* version = field(at(info.get(), 1), "version");
        if (!version || !field(*version, "api_level") || integer(*field(*version, "api_level")) < 11) {
            throw std::runtime_error("Neovim 0.9 or newer is required");
        }
        rpc.call("nvim_ui_attach",
                 std::tuple{80,
                            24,
                            std::map<std::string, bool>{{"rgb", true},
                                                        {"ext_linegrid", true},
                                                        {"ext_multigrid", true},
                                                        {"ext_cmdline", true},
                                                        {"ext_popupmenu", true},
                                                        {"ext_messages", true}}});
        lua(bundled_config(options.palette), std::tuple{channel});
    }

    void update_mode() {
        auto result = rpc.call("nvim_get_mode", std::tuple{});
        const auto* mode_value = field(result.get(), "mode");
        if (!mode_value) {
            return;
        }
        const auto text = string(*mode_value);
        mode = text.starts_with("i") || text.starts_with("R") ? Mode::insert
               : text.starts_with("V")                        ? Mode::visual_line
               : text.starts_with("v") || text.starts_with("\x16") || text.starts_with("s") ||
                       text.starts_with("S")
                   ? Mode::visual
               : text.starts_with("c") ? Mode::command
                                       : Mode::normal;
        const auto* blocking = field(result.get(), "blocking");
        pending = text.starts_with("no") || (blocking && blocking->as<bool>() && mode == Mode::normal);
    }

    // What the views were last copied from: unchanged, the copy (whole grids) is skipped.
    std::uint64_t synced_revision = ~std::uint64_t{0};
    Mode synced_mode = Mode::normal;
    bool synced_pending = false;
    int synced_focus = 0;
    std::size_t synced_views = 0;

    void sync() {
        rpc.pump();
        const auto current = redraw.revision + revision;
        if (current == synced_revision && mode == synced_mode && pending == synced_pending &&
            focused == synced_focus && views.size() == synced_views) {
            return;
        }
        synced_revision = current;
        synced_mode = mode;
        synced_pending = pending;
        synced_focus = focused;
        synced_views = views.size();
        for (const auto& [win, weak] : views) {
            auto view = weak.lock();
            if (!view) {
                continue;
            }
            if (auto it = redraw.windows.find(win); it != redraw.windows.end()) {
                if (auto state = redraw.states.find(it->second); state != redraw.states.end()) {
                    const auto old_cursor = view->value.cursor;
                    view->value = state->second;
                    if (win != focused) {
                        view->value.cursor = old_cursor;
                    }
                }
            }
            if (auto it = metadata.find(win); it != metadata.end()) {
                view->value.document = it->second.document;
                view->value.path = it->second.path;
                view->value.modified = it->second.modified;
                view->value.line = it->second.line;
                view->value.column = it->second.column;
            }
            view->value.mode = mode;
            view->value.pending = pending;
            view->value.revision = redraw.revision + revision;
        }
    }

    std::shared_ptr<View> create(int source = 0) {
        auto result = lua(R"lua(
local source=...
local buf=source==0 and vim.api.nvim_create_buf(true,false) or vim.api.nvim_win_get_buf(source)
local win=vim.api.nvim_open_win(buf,true,{external=true,width=80,height=24})
korin_ui.views[win]=true
if source~=0 then vim.api.nvim_win_set_cursor(win,vim.api.nvim_win_get_cursor(source)) end
korin_ui.snapshot()
return win
)lua",
                          std::tuple{source});
        auto view = std::make_shared<View>();
        view->owner = shared_from_this();
        view->window = integer(result.get());
        views[view->window] = view;
        focused = view->window;
        synced_revision = ~std::uint64_t{0}; // the new view needs its first copy
        update_mode();
        sync();
        return view;
    }
};

Session::Session(SessionOptions options) : impl_(std::make_shared<Impl>(options)) {
}

Session::~Session() = default;

std::shared_ptr<TextBuffer> Session::create_view() {
    return impl_->create();
}

std::shared_ptr<TextBuffer> Session::split_view(const TextBuffer& source) {
    const auto view = impl_->find(source);
    if (!view) {
        throw std::runtime_error("foreign text view");
    }
    return impl_->create(view->window);
}

CommandResult Session::focus(TextBuffer& buffer) {
    const auto view = impl_->find(buffer);
    if (!view) {
        return {false, "foreign text view"};
    }
    return view->run([&](Impl& s) {
        if (s.focused == view->window) {
            return;
        }
        s.rpc.call("nvim_input", std::tuple{std::string("<Esc>")});
        s.lua("local w=...; vim.api.nvim_set_current_win(w); korin_ui.snapshot()", std::tuple{view->window});
        s.focused = view->window;
        s.update_mode();
    });
}

CommandResult Session::close(TextBuffer& buffer, bool force) {
    const auto view = impl_->find(buffer);
    if (!view) {
        return {false, "foreign text view"};
    }
    return view->run([&](Impl& s) {
        s.lua(R"lua(
local win,force=...
local buf=vim.api.nvim_win_get_buf(win)
local count=0
for w,_ in pairs(korin_ui.views) do
  if vim.api.nvim_win_is_valid(w) and vim.api.nvim_win_get_buf(w)==buf then count=count+1 end
end
if vim.bo[buf].modified and count<=1 and not force then error('E37: No write since last change') end
vim.api.nvim_win_close(win,true)
korin_ui.views[win]=nil
korin_ui.snapshot()
)lua",
              std::tuple{view->window, force});
        s.views.erase(view->window);
    });
}

bool Session::poll() {
    const auto old = impl_->redraw.revision + impl_->revision;
    impl_->rpc.pump();
    impl_->update_mode();
    impl_->sync();
    return old != impl_->redraw.revision + impl_->revision;
}

const TextPrompt& Session::prompt() const {
    return impl_->redraw.prompt;
}

const TextPopup& Session::popup() const {
    return impl_->redraw.popup;
}

const CommandResult& Session::message() const {
    return impl_->redraw.message;
}

bool Session::alive() const {
    return impl_->rpc.alive();
}

} // namespace kr::ui::neovim
