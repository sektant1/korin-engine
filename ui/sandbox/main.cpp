// sandbox: vim-korin running as a library on the app helper. Splits, the status line,
// the `:` command line and the `~` console, all driven by ModalInput and one
// CommandRegistry.
//
//   sandbox [--scale N] [--size WxH] [--config init.lua] [--keys KEYS] [--screenshot out.png]
//
// Config: --config FILE, else ~/.config/vim-korin/init.lua, else sandbox/init.lua
// (an example of the vk Lua API). :ReloadConfig loads it again.
//
// KEYS is vim notation, replayed before the first frame: ":vsp<CR><C-w>l~help<CR>".
// --screenshot renders one frame, writes it and exits.
//
// Keys: `:` commands · `~` or `` ` `` console · `i` INSERT · Ctrl+h/j/k/l and
// <C-w>h/j/k/l/s/v/c/o for windows (counts work: 2<C-w>l).
// Commands: :sp :vsp :close :only :q :wincmd :echo :help :clear :map :set
// :ReloadConfig :lua :source, and the sample host commands :BuildGame and :DebugStart.
#include "vimkorin/app/image_io.hpp"
#include "vimkorin/app/vk_context.hpp"
#include "vimkorin/app/window.hpp"
#include "vimkorin/command_line.hpp"
#include "vimkorin/command_registry.hpp"
#include "vimkorin/console.hpp"
#include "vimkorin/focus.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/key_notation.hpp"
#include "vimkorin/lua/runtime.hpp"
#include "vimkorin/modal_input.hpp"
#include "vimkorin/sdl3/platform.hpp"
#include "vimkorin/split_view.hpp"
#include "vimkorin/status_line.hpp"
#include "vimkorin/vulkan/renderer.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace vk = vimkorin;
namespace app = vimkorin::app;

namespace {

struct Options {
    int scale = 0;  // 0: from the display
    int width = 1280, height = 800;
    std::string keys;
    std::string screenshot;
    std::string config;
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--scale" && more) o.scale = std::atoi(argv[++i]);
        else if (a == "--size" && more) std::sscanf(argv[++i], "%dx%d", &o.width, &o.height);
        else if (a == "--keys" && more) o.keys = argv[++i];
        else if (a == "--screenshot" && more) o.screenshot = argv[++i];
        else if (a == "--config" && more) o.config = argv[++i];
    }
    return o;
}

std::string pick_config(const std::string& flag) {
    if (!flag.empty()) return flag;
    const std::string user = vk::lua::default_config_path("vim-korin");
    if (std::filesystem::exists(user)) return user;
    return VIMKORIN_SANDBOX_INIT;  // the example next to this file
}

class Editor {
public:
    explicit Editor(std::string config) : input_(registry_), config_(std::move(config)) {
        // [a | b / 1], like :vsp then :sp. As in Neovim, focus follows the newest window.
        tree_.vsplit(1);
        focused_ = tree_.hsplit(1);
        add_commands();
        add_mappings();
        load_config();
    }

    vk::ModalInput& input() { return input_; }
    bool quit() const { return quit_; }

    void key(const vk::KeyEvent& ev, std::int64_t now_ms) {
        last_key_ = vk::key_notation(ev);
        input_.handle(ev, now_ms);
        // :ReloadConfig may run from inside Lua (a mapping or vk.cmd); the old Lua
        // state can only go away once nothing of it is on the stack.
        if (reload_pending_) {
            reload_pending_ = false;
            load_config();
        }
    }

    void build_frame(vk::Canvas& c, int w, int h) {
        const vk::Theme& th = c.theme();
        const vk::CellMetrics& m = c.metrics();
        const int cmd_h = vk::command_line_height(m);
        const int status_h = vk::status_line_height(th, m);
        const vk::Rect windows_px{0, 0, w, std::max(0, h - status_h - cmd_h)};
        grid_ = vk::grid_for(windows_px, m);
        layout_ = tree_.layout(grid_);
        const auto views = vk::draw_split_view(c, layout_, grid_, windows_px);

        // Each window shows a small text buffer; rows past its end start with "~" (6.11).
        const vk::WindowId first = tree_.windows().front();
        for (const auto& v : views) {
            const auto lines = v.id == first ? cheat_sheet() : window_info(v);
            for (int row = 0; row < v.cells.rows; ++row) {
                const int y = v.px.y + row * m.cell_h();
                if (row >= static_cast<int>(lines.size())) {
                    c.text(v.px.x, y, m.cell_h(), vk::FontRole::grid, vk::Token::muted, "~");
                    continue;
                }
                int x = v.px.x;
                for (const auto& run : lines[static_cast<std::size_t>(row)]) {
                    const std::string t = vk::ellipsize(run.text, (v.px.right() - x) / m.cell_w());
                    x = c.text(x, y, m.cell_h(), vk::FontRole::grid, run.color, t, run.bold);
                }
            }
        }
        if (!input_.console_open()) vk::draw_focus_outline(c, views, focused_);

        vk::StatusLine s;
        s.mode = input_.mode();
        s.name = std::filesystem::path(config_).filename().string();
        s.fields = {"key " + (last_key_.empty() ? std::string("-") : last_key_),
                    "win " + std::to_string(focused_),
                    std::to_string(tree_.window_count()) + " windows"};
        const vk::Rect status_px{0, windows_px.bottom(), w, status_h};
        vk::draw_status_line(c, vk::layout_status_line(s, status_px, th, m));

        const vk::Rect cmd_px{0, status_px.bottom(), w, h - status_px.bottom()};
        vk::draw_command_line(c, vk::layout_command_line(vk::command_line_view(input_), cmd_px, th, m));

        if (input_.console_open())
            vk::draw_console(c, vk::layout_console(input_.console_log(), input_.console_input(),
                                                   {0, 0, w, h}, th, m));
    }

private:
    using Result = vk::CommandResult;

    struct Run {
        std::string text;
        vk::Token color = vk::Token::text;
        bool bold = false;
    };
    using Line = std::vector<Run>;

    // Keys to try, in the first window.
    static std::vector<Line> cheat_sheet() {
        using T = vk::Token;
        std::vector<Line> out = {
            {{"#", T::accent, true}, {" vim-korin sandbox", T::text, true}},
            {},
        };
        const std::pair<const char*, const char*> rows[] = {
            {":", "command line (try :help, :map)"},
            {"~ `", "console; <Esc> closes it"},
            {"i <Esc>", "INSERT and back (jk too)"},
            {"Ctrl+hjkl", "move focus"},
            {"<C-w>s v c o", "split, vsplit, close, only"},
            {"2<C-w>l", "counts"},
            {"<Space>b", "BuildGame (init.lua)"},
            {"<Space>d", "DebugStart, fails on purpose"},
            {"<Space>r", ":Rebuild, made in Lua"},
            {"3<Space>c", "Lua mapping with a count"},
            {":Hello :Oops", "Lua commands"},
            {":lua =1+2", "run Lua, print the value"},
            {":ReloadConfig", "load init.lua again"},
            {":q", "close window; quit on the last"},
        };
        for (const auto& [k, d] : rows) {
            std::string key = k;
            key.resize(std::max<std::size_t>(key.size() + 1, 15), ' ');
            out.push_back({{key, T::text, false}, {d, T::muted, false}});
        }
        return out;
    }

    std::vector<Line> window_info(const vk::WindowView& v) const {
        using T = vk::Token;
        const bool focused = v.id == focused_;
        return {
            {{focused ? "> " : "  ", T::accent, true},
             {"window " + std::to_string(v.id), T::text, focused}},
            {{"  " + std::to_string(v.cells.cols) + " x " + std::to_string(v.cells.rows) + " cells",
              T::muted, false}},
        };
    }

    void load_config() {
        lua_.reset();  // removes the old config's maps and commands first
        lua_ = std::make_unique<vk::lua::Runtime>(input_);
        const Result r = lua_->load_config(config_);
        if (!r.ok) input_.echo(r.message, false);
        else input_.echo("loaded " + config_);
    }

    static std::string rhs_text(const vk::KeyAction& a) {
        if (a.fn) return a.owner ? "<Lua function>" : "<C++ callback>";
        return vk::keys_notation(a.keys);
    }

    Result wincmd(std::string_view arg, int count) {
        if (arg.size() != 1) return {false, "E471: Argument required"};
        const int n = std::max(1, count);
        auto move = [&](vk::Direction d) {
            for (int i = 0; i < n; ++i) focused_ = vk::focus_neighbor(layout_, focused_, d);
            return Result{};
        };
        switch (arg[0]) {
            case 'h': return move(vk::Direction::left);
            case 'j': return move(vk::Direction::down);
            case 'k': return move(vk::Direction::up);
            case 'l': return move(vk::Direction::right);
            case 's': return split(vk::SplitAxis::horizontal);
            case 'v': return split(vk::SplitAxis::vertical);
            case 'c': return close();
            case 'o': return only();
            default: return {false, "E474: Invalid argument: " + std::string(arg)};
        }
    }

    Result split(vk::SplitAxis axis) {
        const vk::WindowId id = tree_.split(focused_, axis);
        if (id == vk::kNoWindow) return {false, "E36: Not enough room"};
        focused_ = id;
        relayout();
        return {};
    }

    Result close() {
        if (tree_.window_count() == 1) return {false, "E444: Cannot close last window"};
        const auto order = tree_.windows();
        const auto it = std::find(order.begin(), order.end(), focused_);
        const vk::WindowId next = (it + 1 != order.end()) ? *(it + 1) : *(it - 1);
        tree_.close(focused_);
        focused_ = next;
        relayout();
        return {};
    }

    Result only() {
        for (vk::WindowId id : tree_.windows())
            if (id != focused_) tree_.close(id);
        relayout();
        return {};
    }

    // Commands that change the tree also need fresh geometry before the next frame,
    // so a following <C-w>l in the same key replay sees the new layout.
    void relayout() { layout_ = tree_.layout(grid_); }

    void add_commands() {
        auto& r = registry_;
        r.add("split", [this](const vk::CommandArgs&) { return split(vk::SplitAxis::horizontal); },
              {.min_abbrev = 2, .help = "split the window, new one above"});
        r.add("vsplit", [this](const vk::CommandArgs&) { return split(vk::SplitAxis::vertical); },
              {.min_abbrev = 2, .help = "split the window, new one on the left"});
        r.add("close", [this](const vk::CommandArgs&) { return close(); },
              {.min_abbrev = 3, .help = "close the window"});
        r.add("only", [this](const vk::CommandArgs&) { return only(); },
              {.min_abbrev = 2, .help = "close every other window"});
        r.add("quit", [this](const vk::CommandArgs&) {
                  if (tree_.window_count() == 1) quit_ = true;
                  else close();
                  return Result{};
              },
              {.min_abbrev = 1, .help = "close the window; quit on the last one"});
        r.add("wincmd", [this](const vk::CommandArgs& a) { return wincmd(a.args, 1); },
              {.min_abbrev = 4, .help = "window command: h j k l s v c o"});
        r.add("echo", [](const vk::CommandArgs& a) { return Result{true, std::string(a.args)}; },
              {.min_abbrev = 2, .help = "show text on the command line"});
        r.add("help", [this](const vk::CommandArgs&) {
                  input_.set_console_open(true);
                  std::size_t w = 0;
                  for (const auto* c : registry_.list()) w = std::max(w, c->name.size());
                  for (const auto* c : registry_.list())
                      input_.print(c->name + std::string(w + 2 - c->name.size(), ' ') + c->help);
                  return Result{};
              },
              {.min_abbrev = 1, .help = "list commands in the console"});
        r.add("clear", [this](const vk::CommandArgs&) { input_.clear_console(); return Result{}; },
              {.help = "clear the console"});
        r.add("map", [this](const vk::CommandArgs&) {
                  input_.set_console_open(true);
                  const std::pair<vk::Mode, const char*> modes[] = {
                      {vk::Mode::normal, "n"}, {vk::Mode::insert, "i"}, {vk::Mode::command, "c"}};
                  for (const auto& [mode, tag] : modes)
                      for (const auto& [lhs, action] : input_.keymap(mode)->all()) {
                          std::string l = vk::keys_notation(lhs);
                          l.resize(std::max<std::size_t>(l.size() + 1, 14), ' ');
                          input_.print(std::string(tag) + "  " + l + rhs_text(action) +
                                       (action.desc.empty() ? "" : "  " + action.desc));
                      }
                  return Result{};
              },
              {.min_abbrev = 3, .help = "list mappings in the console"});
        r.add("set", [this](const vk::CommandArgs& a) -> Result {
                  const std::string arg(a.args);
                  if (arg.empty() || arg == "timeoutlen?" || arg == "timeoutlen")
                      return {true, "timeoutlen=" + std::to_string(input_.options().timeout_ms)};
                  if (arg.starts_with("timeoutlen=")) {
                      try {
                          input_.options().timeout_ms = std::max(0, std::stoi(arg.substr(11)));
                          return {};
                      } catch (const std::exception&) {}
                      return {false, "E521: Number required after =: " + arg};
                  }
                  return {false, "E518: Unknown option: " + arg};
              },
              {.min_abbrev = 2, .help = "set timeoutlen=N, or show it"});
        r.add("ReloadConfig", [this](const vk::CommandArgs&) {
                  reload_pending_ = true;
                  return Result{};
              },
              {.help = "load the init.lua again"});

        // Sample host commands: what an engine would register (guide 8: feedback is text).
        r.add("BuildGame", [](const vk::CommandArgs& a) {
                  return Result{true, std::string("ok build started") + (a.bang ? " (clean)" : "") +
                                          " (sandbox has no game)"};
              },
              {.help = "build the game (sample)"});
        r.add("DebugStart", [](const vk::CommandArgs&) {
                  return Result{false, "E9001: DebugStart: sandbox has no debugger"};
              },
              {.help = "start the debugger (sample)"});
    }

    void add_mappings() {
        auto win = [this](char c) {
            return [this, c](int count) { return wincmd(std::string(1, c), count); };
        };
        for (char c : std::string("hjkl")) {
            input_.map(vk::Mode::normal, std::string("<C-") + c + ">", win(c), "focus window");
            input_.map(vk::Mode::normal, std::string("<C-w>") + c, win(c), "focus window");
        }
        for (char c : std::string("svco"))
            input_.map(vk::Mode::normal, std::string("<C-w>") + c, win(c), "window command");
    }

    vk::LayoutTree tree_;
    vk::WindowId focused_ = vk::kNoWindow;
    vk::CellRect grid_;
    vk::Layout layout_;
    vk::CommandRegistry registry_;
    vk::ModalInput input_;
    std::string config_;
    std::unique_ptr<vk::lua::Runtime> lua_;  // declared last: goes first
    std::string last_key_;
    bool reload_pending_ = false;
    bool quit_ = false;
};

}  // namespace

int main(int argc, char** argv) {
    const Options opt = parse(argc, argv);
    try {
        app::Window window({"vim-korin sandbox", opt.width, opt.height});
        app::VkContextDesc vdesc;
#ifndef NDEBUG
        vdesc.validation = true;
#endif
        app::VkContext vkc(window.sdl(), vdesc);
        vk::FontAtlas atlas;
        vk::vulkan::Renderer renderer(
            {vkc.physical_device(), vkc.device(), vkc.swap_format(), app::VkContext::kFramesInFlight},
            atlas);
        const vk::Theme theme;

        int scale = opt.scale > 0 ? opt.scale : vk::sdl3::integer_scale(window.sdl());
        vk::CellMetrics metrics = vk::measure_cell_metrics(atlas, theme, scale);
        Editor ed(pick_config(opt.config));

        // Lay out once so replayed keys see real geometry.
        auto layout_once = [&] {
            int w, h;
            window.pixel_size(w, h);
            vk::DrawList scratch;
            vk::Canvas c(theme, metrics, scratch);
            ed.build_frame(c, w, h);
        };
        layout_once();
        for (const auto& k : vk::parse_keys(opt.keys)) {
            ed.key(k, 0);
            layout_once();
        }

        vk::DrawList dl;
        bool dirty = true;
        while (!ed.quit()) {
            if (dirty) {
                int w, h;
                window.pixel_size(w, h);
                dl.clear();
                vk::Canvas c(theme, metrics, dl);
                ed.build_frame(c, w, h);
                if (auto frame = vkc.begin_frame(w, h)) {
                    renderer.prepare(frame->cmd, frame->frame_index, theme, metrics, dl);
                    vkc.begin_rendering(*frame, vk::vulkan::clear_color(theme, vk::Token::desk,
                                                                        vkc.swap_format()));
                    renderer.draw(frame->cmd, frame->frame_index, frame->extent);
                    vkc.end_rendering(*frame);
                    app::Readback rb;
                    vkc.end_frame(*frame, opt.screenshot.empty() ? nullptr : &rb);
                    dirty = false;
                    if (!opt.screenshot.empty()) {
                        if (!app::write_png(opt.screenshot, rb.width, rb.height, rb.rgba)) {
                            std::fprintf(stderr, "error: cannot write %s\n", opt.screenshot.c_str());
                            return 1;
                        }
                        std::printf("wrote %s (%dx%d, %dx)\n", opt.screenshot.c_str(), rb.width,
                                    rb.height, scale);
                        return 0;
                    }
                } else {
                    SDL_Delay(16);  // minimized or swapchain out of date: try again
                    continue;
                }
            }

            // Still UI: sleep until something happens (guide 1, "Still"). A pending key
            // sequence wakes us at its timeout.
            SDL_Event e;
            const std::int64_t deadline = ed.input().next_deadline();
            const auto now = static_cast<std::int64_t>(SDL_GetTicks());
            const bool got = deadline < 0
                ? SDL_WaitEvent(&e)
                : SDL_WaitEventTimeout(&e, static_cast<Sint32>(std::max<std::int64_t>(0, deadline - now)));
            if (!got) {
                if (deadline >= 0) {
                    ed.input().tick(static_cast<std::int64_t>(SDL_GetTicks()));
                    dirty = true;
                }
                continue;
            }
            do {
                switch (e.type) {
                    case SDL_EVENT_QUIT: return 0;
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    case SDL_EVENT_WINDOW_EXPOSED: dirty = true; break;
                    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                        if (opt.scale <= 0) {
                            scale = vk::sdl3::integer_scale(window.sdl());
                            atlas.reset();
                            metrics = vk::measure_cell_metrics(atlas, theme, scale);
                        }
                        dirty = true;
                        break;
                    default:
                        if (auto ev = vk::sdl3::translate_key(e)) {
                            ed.key(*ev, static_cast<std::int64_t>(SDL_GetTicks()));
                            dirty = true;
                        }
                }
            } while (SDL_PollEvent(&e));
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
    return 0;
}
