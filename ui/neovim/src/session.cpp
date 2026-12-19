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
                std::string text = keyNotation(key);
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
                s.updateMode();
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
    Mode mode = Mode::Normal;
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
              options.timeoutMs),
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
        lua(bundledConfig(options.palette), std::tuple{channel});
    }

    void updateMode() {
        auto result = rpc.call("nvim_get_mode", std::tuple{});
        const auto* modeValue = field(result.get(), "mode");
        if (!modeValue) {
            return;
        }
        const auto text = string(*modeValue);
        mode = text.starts_with("i") || text.starts_with("R") ? Mode::Insert
               : text.starts_with("V")                        ? Mode::VisualLine
               : text.starts_with("v") || text.starts_with("\x16") || text.starts_with("s") ||
                       text.starts_with("S")
                   ? Mode::Visual
               : text.starts_with("c") ? Mode::Command
                                       : Mode::Normal;
        const auto* blocking = field(result.get(), "blocking");
        pending = text.starts_with("no") || (blocking && blocking->as<bool>() && mode == Mode::Normal);
    }

    // What the views were last copied from: unchanged, the copy (whole grids) is skipped.
    std::uint64_t syncedRevision = ~std::uint64_t{0};
    Mode syncedMode = Mode::Normal;
    bool syncedPending = false;
    int syncedFocus = 0;
    std::size_t syncedViews = 0;

    void sync() {
        rpc.pump();
        const auto current = redraw.revision + revision;
        if (current == syncedRevision && mode == syncedMode && pending == syncedPending &&
            focused == syncedFocus && views.size() == syncedViews) {
            return;
        }
        syncedRevision = current;
        syncedMode = mode;
        syncedPending = pending;
        syncedFocus = focused;
        syncedViews = views.size();
        for (const auto& [win, weak] : views) {
            auto view = weak.lock();
            if (!view) {
                continue;
            }
            if (auto it = redraw.windows.find(win); it != redraw.windows.end()) {
                if (auto state = redraw.states.find(it->second); state != redraw.states.end()) {
                    const auto oldCursor = view->value.cursor;
                    view->value = state->second;
                    if (win != focused) {
                        view->value.cursor = oldCursor;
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
        syncedRevision = ~std::uint64_t{0}; // the new view needs its first copy
        updateMode();
        sync();
        return view;
    }
};

Session::Session(SessionOptions options) : m_impl(std::make_shared<Impl>(options)) {
}

Session::~Session() = default;

std::shared_ptr<TextBuffer> Session::createView() {
    return m_impl->create();
}

std::shared_ptr<TextBuffer> Session::splitView(const TextBuffer& source) {
    const auto view = m_impl->find(source);
    if (!view) {
        throw std::runtime_error("foreign text view");
    }
    return m_impl->create(view->window);
}

CommandResult Session::focus(TextBuffer& buffer) {
    const auto view = m_impl->find(buffer);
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
        s.updateMode();
    });
}

CommandResult Session::close(TextBuffer& buffer, bool force) {
    const auto view = m_impl->find(buffer);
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
    const auto old = m_impl->redraw.revision + m_impl->revision;
    m_impl->rpc.pump();
    m_impl->updateMode();
    m_impl->sync();
    return old != m_impl->redraw.revision + m_impl->revision;
}

const TextPrompt& Session::prompt() const {
    return m_impl->redraw.prompt;
}

const TextPopup& Session::popup() const {
    return m_impl->redraw.popup;
}

const CommandResult& Session::message() const {
    return m_impl->redraw.message;
}

bool Session::alive() const {
    return m_impl->rpc.alive();
}

} // namespace kr::ui::neovim
