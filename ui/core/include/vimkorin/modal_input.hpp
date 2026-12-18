// ModalInput: the one global input state machine (CLAUDE.md, architecture 3).
//
// Keys go through the current mode's keymap first; keys no mapping takes fall to the
// mode's own handling:
//
//   Normal   `:` Command mode · `i` Insert · `` ` `` / `~` open the console
//   Insert   <Esc> back to Normal (text editing comes with the Neovim panel)
//   Command  typing edits the line · <CR> runs it · <Esc> cancels
//   Console  (while open, it takes every key) <CR> runs the line ·
//            `` ` `` `~` <Esc> close it
//
// `:` commands, the console and mappings all run through one CommandRegistry.
#pragma once

#include "vimkorin/command_registry.hpp"
#include "vimkorin/keymap.hpp"
#include "vimkorin/line_editor.hpp"
#include "vimkorin/mode.hpp"
#include "vimkorin/text_buffer.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace vimkorin {

struct ConsoleLine {
    enum class Kind : unsigned char { input, output, error };
    Kind kind = Kind::output;
    std::string text;  // without the prompt or `error: ` prefix
};

struct InputOptions {
    int timeout_ms = 1000;                // vim 'timeoutlen'
    char32_t leader = U' ';               // 'mapleader' (Space; Vim's is backslash), read when mapping
    std::size_t console_max_lines = 500;  // scrollback cap
};

class ModalInput {
public:
    explicit ModalInput(CommandRegistry& registry, InputOptions options = {});

    void handle(const KeyEvent& ev, std::int64_t now_ms);
    void tick(std::int64_t now_ms);           // resolves key sequences that timed out
    void set_text_buffer(TextBuffer*);
    void sync_text_mode(Mode);
    bool host_command_active() const { return host_command_; }
    std::int64_t next_deadline() const;       // when tick() has work; -1 if none

    Mode mode() const { return mode_; }
    const LineEditor& command_line() const { return cmdline_; }
    const CommandResult& message() const { return message_; }
    std::string pending_keys() const { return seq_.pending(); }
    // The pending sequence apart from its count, and when its last key came in.
    const std::vector<KeyEvent>& pending_sequence() const { return seq_.pending_sequence(); }
    int pending_count() const { return seq_.pending_count(); }
    std::int64_t pending_since() const { return seq_.last_key_ms(); }
    // Drops the pending keys without running anything (a which-key popup takes over).
    void cancel_pending() { seq_.reset(); }

    bool console_open() const { return console_open_; }
    void set_console_open(bool open);
    const LineEditor& console_input() const { return console_in_; }
    const std::deque<ConsoleLine>& console_log() const { return log_; }
    void print(std::string text, ConsoleLine::Kind kind = ConsoleLine::Kind::output);
    void clear_console() { log_.clear(); }

    // Inserts text into the line being typed: the console prompt when open, else the
    // `:` command line when it is vim-korin's own. false when neither takes text.
    bool paste(std::string_view utf8);

    // Runs a command line; its result becomes the command line message.
    CommandResult execute(std::string_view line);
    void echo(std::string text, bool ok = true) { message_ = {ok, std::move(text)}; }

    // Mappings for Mode::normal, Mode::insert or Mode::command; `lhs` in vim notation,
    // with <leader> read from options() now.
    void map(Mode mode, std::string_view lhs, std::string_view rhs_keys, std::string desc = {});
    void map(Mode mode, std::string_view lhs, std::function<CommandResult(int)> fn,
             std::string desc = {});
    void map(Mode mode, std::string_view lhs, KeyAction action);
    bool unmap(Mode mode, std::string_view lhs);
    // Removes every mapping added with this owner, in every mode.
    void unmap_owned_by(const void* owner);
    Keymap* keymap(Mode mode);
    const Keymap* keymap(Mode mode) const;

    InputOptions& options() { return options_; }
    const InputOptions& options() const { return options_; }
    CommandRegistry& registry() { return registry_; }

private:
    void dispatch(const std::vector<KeyFeed>& feeds);
    void run_action(const KeyAction& action, int count);
    void handle_unmapped(const KeyEvent& ev);
    void handle_console(const KeyEvent& ev);
    void set_mode(Mode m);

    CommandRegistry& registry_;
    InputOptions options_;
    Mode mode_ = Mode::normal;
    TextBuffer* text_ = nullptr;
    bool host_command_ = false;
    LineEditor cmdline_;
    CommandResult message_;
    Keymap normal_, insert_, command_;
    KeySequencer seq_;
    bool console_open_ = false;
    LineEditor console_in_;
    std::deque<ConsoleLine> log_;
};

}  // namespace vimkorin
