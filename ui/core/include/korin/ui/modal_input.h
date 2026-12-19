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

#include "korin/ui/command_registry.h"
#include "korin/ui/keymap.h"
#include "korin/ui/line_editor.h"
#include "korin/ui/mode.h"
#include "korin/ui/text_buffer.h"

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace kr::ui {

struct ConsoleLine {
    enum class Kind : unsigned char { Input, Output, Error };
    Kind kind = Kind::Output;
    std::string text; // without the prompt or `error: ` prefix
};

struct InputOptions {
    int timeoutMs = 1000;              // vim 'timeoutlen'
    char32_t leader = U' ';            // 'mapleader' (Space; Vim's is backslash), read when mapping
    std::size_t consoleMaxLines = 500; // scrollback cap
};

class ModalInput {
  public:
    explicit ModalInput(CommandRegistry& registry, InputOptions options = {});

    void handle(const KeyEvent& ev, std::int64_t nowMs);
    void tick(std::int64_t nowMs); // resolves key sequences that timed out
    void setTextBuffer(TextBuffer*);
    void syncTextMode(Mode);

    bool hostCommandActive() const { return m_hostCommand; }

    std::int64_t nextDeadline() const; // when tick() has work; -1 if none

    Mode mode() const { return m_mode; }

    const LineEditor& commandLine() const { return m_cmdline; }

    const CommandResult& message() const { return m_message; }

    std::string pendingKeys() const { return m_seq.pending(); }

    // The pending sequence apart from its count, and when its last key came in.
    const std::vector<KeyEvent>& pendingSequence() const { return m_seq.pendingSequence(); }

    int pendingCount() const { return m_seq.pendingCount(); }

    std::int64_t pendingSince() const { return m_seq.lastKeyMs(); }

    // Drops the pending keys without running anything (a which-key popup takes over).
    void cancelPending() { m_seq.reset(); }

    bool consoleOpen() const { return m_consoleOpen; }

    void setConsoleOpen(bool open);

    const LineEditor& consoleInput() const { return m_consoleIn; }

    const std::deque<ConsoleLine>& consoleLog() const { return m_log; }

    void print(std::string text, ConsoleLine::Kind kind = ConsoleLine::Kind::Output);

    void clearConsole() { m_log.clear(); }

    // Inserts text into the line being typed: the console prompt when open, else the
    // `:` command line when it is Korin UI's own. false when neither takes text.
    bool paste(std::string_view utf8);

    // Runs a command line; its result becomes the command line message.
    CommandResult execute(std::string_view line);

    void echo(std::string text, bool ok = true) { m_message = {ok, std::move(text)}; }

    // Mappings for Mode::Normal, Mode::Insert or Mode::Command; `lhs` in vim notation,
    // with <leader> read from options() now.
    void map(Mode mode, std::string_view lhs, std::string_view rhsKeys, std::string desc = {});
    void map(Mode mode, std::string_view lhs, std::function<CommandResult(int)> fn, std::string desc = {});
    void map(Mode mode, std::string_view lhs, KeyAction action);
    bool unmap(Mode mode, std::string_view lhs);
    // Removes every mapping added with this owner, in every mode.
    void unmapOwnedBy(const void* owner);
    Keymap* keymap(Mode mode);
    const Keymap* keymap(Mode mode) const;

    InputOptions& options() { return m_options; }

    const InputOptions& options() const { return m_options; }

    CommandRegistry& registry() { return m_registry; }

  private:
    void dispatch(const std::vector<KeyFeed>& feeds);
    void runAction(const KeyAction& action, int count);
    void handleUnmapped(const KeyEvent& ev);
    void handleConsole(const KeyEvent& ev);
    void setMode(Mode m);

    CommandRegistry& m_registry;
    InputOptions m_options;
    Mode m_mode = Mode::Normal;
    TextBuffer* m_text = nullptr;
    bool m_hostCommand = false;
    LineEditor m_cmdline;
    CommandResult m_message;
    Keymap m_normal, m_insert, m_command;
    KeySequencer m_seq;
    bool m_consoleOpen = false;
    LineEditor m_consoleIn;
    std::deque<ConsoleLine> m_log;
};

} // namespace kr::ui
