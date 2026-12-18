#include "korin/ui/modal_input.h"

#include "korin/ui/key_notation.h"

namespace kr::ui {

namespace {
bool is_console_toggle(const KeyEvent& ev) {
    return ev.mods == mod_none && (ev.key == U'`' || ev.key == U'~');
}
} // namespace

ModalInput::ModalInput(CommandRegistry& registry, InputOptions options)
    : registry_(registry), options_(options) {
}

Keymap* ModalInput::keymap(Mode mode) {
    switch (mode) {
    case Mode::normal:
        return &normal_;
    case Mode::insert:
        return &insert_;
    case Mode::command:
        return &command_;
    default:
        return nullptr;
    }
}

const Keymap* ModalInput::keymap(Mode mode) const {
    return const_cast<ModalInput*>(this)->keymap(mode);
}

void ModalInput::set_mode(Mode m) {
    mode_ = m;
    seq_.reset();
}

void ModalInput::set_text_buffer(TextBuffer* text) {
    if (text_ == text) {
        return;
    }
    seq_.reset();
    text_ = text;
    if (text_) {
        sync_text_mode(text_->state().mode);
    }
}

void ModalInput::sync_text_mode(Mode mode) {
    if (!host_command_ && !console_open_ && mode_ != mode) {
        set_mode(mode);
    }
}

void ModalInput::set_console_open(bool open) {
    console_open_ = open;
    seq_.reset();
    if (!open) {
        console_in_.clear();
    }
}

void ModalInput::handle(const KeyEvent& ev, std::int64_t now_ms) {
    if (text_) {
        sync_text_mode(text_->state().mode);
    }
    if (console_open_) {
        handle_console(ev);
        return;
    }
    Keymap* map = keymap(mode_);
    if (!map) {
        handle_unmapped(ev);
        return;
    }
    dispatch(seq_.feed(*map, ev, now_ms, mode_ == Mode::normal && (!text_ || !text_->state().pending)));
}

void ModalInput::tick(std::int64_t now_ms) {
    if (Keymap* map = keymap(mode_)) {
        dispatch(seq_.timeout(*map, now_ms, options_.timeout_ms));
    }
}

std::int64_t ModalInput::next_deadline() const {
    return seq_.deadline(options_.timeout_ms);
}

void ModalInput::dispatch(const std::vector<KeyFeed>& feeds) {
    for (const auto& f : feeds) {
        switch (f.kind) {
        case KeyFeed::Kind::matched:
            run_action(f.action, f.count);
            break;
        case KeyFeed::Kind::unmapped:
            if (text_ && f.count > 0) {
                for (char digit : std::to_string(f.count)) {
                    handle_unmapped({static_cast<char32_t>(digit)});
                }
            }
            for (const auto& k : f.keys) {
                if (console_open_) {
                    handle_console(k);
                } else {
                    handle_unmapped(k);
                }
            }
            break;
        case KeyFeed::Kind::cancelled:
            if (text_) {
                handle_unmapped({key::escape});
            }
            break;
        }
    }
}

void ModalInput::run_action(const KeyAction& action, int count) {
    if (action.fn) {
        CommandResult r = action.fn(count);
        if (!r.ok || !r.message.empty()) {
            message_ = std::move(r);
        }
        return;
    }
    // noremap: the right-hand side never goes through the keymaps again.
    for (const auto& k : action.keys) {
        if (console_open_) {
            handle_console(k);
        } else {
            handle_unmapped(k);
        }
    }
}

void ModalInput::handle_unmapped(const KeyEvent& ev) {
    if (text_ && !host_command_) {
        sync_text_mode(text_->state().mode);
        if (mode_ == Mode::normal && !text_->state().pending && ev == KeyEvent{U':'}) {
            cmdline_.clear();
            host_command_ = true;
            set_mode(Mode::command);
        } else if (mode_ == Mode::normal && !text_->state().pending && is_console_toggle(ev)) {
            set_console_open(true);
        } else {
            const auto result = text_->key(ev);
            if (!result.ok || !result.message.empty()) {
                message_ = result;
            } else {
                message_ = {};
            }
            sync_text_mode(text_->state().mode);
        }
        return;
    }
    switch (mode_) {
    case Mode::normal:
        if (ev.mods != mod_none) {
            return;
        }
        if (ev.key == U':') {
            cmdline_.clear();
            host_command_ = true;
            set_mode(Mode::command);
        } else if (ev.key == U'i') {
            message_ = {};
            set_mode(Mode::insert);
        } else if (is_console_toggle(ev)) {
            set_console_open(true);
        }
        return;
    case Mode::insert:
    case Mode::visual:
    case Mode::visual_line:
        if (ev == KeyEvent{key::escape}) {
            set_mode(Mode::normal);
        }
        return;
    case Mode::command:
        if (ev == KeyEvent{key::enter}) {
            const std::string line = cmdline_.text();
            cmdline_.commit();
            host_command_ = false;
            set_mode(Mode::normal);
            execute(line);
        } else if (ev == KeyEvent{key::escape} || (ev == KeyEvent{key::backspace} && cmdline_.empty())) {
            cmdline_.clear();
            host_command_ = false;
            set_mode(Mode::normal);
        } else {
            cmdline_.handle(ev);
        }
        return;
    }
}

bool ModalInput::paste(std::string_view utf8) {
    if (console_open_) {
        console_in_.insert(utf8);
    } else if (mode_ == Mode::command && host_command_) {
        cmdline_.insert(utf8);
    } else {
        return false;
    }
    return true;
}

void ModalInput::handle_console(const KeyEvent& ev) {
    if (is_console_toggle(ev) || ev == KeyEvent{key::escape}) {
        set_console_open(false);
        return;
    }
    if (ev != KeyEvent{key::enter}) {
        console_in_.handle(ev);
        return;
    }
    const std::string line = console_in_.text();
    console_in_.commit();
    if (line.find_first_not_of(" \t") == std::string::npos) {
        return;
    }
    print(line, ConsoleLine::Kind::input);
    const CommandResult r = registry_.run(line);
    if (!r.ok) {
        print(r.message, ConsoleLine::Kind::error);
    } else if (!r.message.empty()) {
        print(r.message);
    }
}

void ModalInput::print(std::string text, ConsoleLine::Kind kind) {
    log_.push_back({kind, std::move(text)});
    while (log_.size() > options_.console_max_lines) {
        log_.pop_front();
    }
}

CommandResult ModalInput::execute(std::string_view line) {
    message_ = registry_.run(line);
    return message_;
}

void ModalInput::map(Mode mode, std::string_view lhs, std::string_view rhs_keys, std::string desc) {
    if (Keymap* m = keymap(mode)) {
        KeyAction a;
        a.keys = parse_keys(rhs_keys, options_.leader);
        a.desc = std::move(desc);
        m->set(parse_keys(lhs, options_.leader), std::move(a));
    }
}

void ModalInput::map(Mode mode,
                     std::string_view lhs,
                     std::function<CommandResult(int)> fn,
                     std::string desc) {
    if (Keymap* m = keymap(mode)) {
        KeyAction a;
        a.fn = std::move(fn);
        a.desc = std::move(desc);
        m->set(parse_keys(lhs, options_.leader), std::move(a));
    }
}

void ModalInput::map(Mode mode, std::string_view lhs, KeyAction action) {
    if (Keymap* m = keymap(mode)) {
        m->set(parse_keys(lhs, options_.leader), std::move(action));
    }
}

void ModalInput::unmap_owned_by(const void* owner) {
    if (!owner) {
        return;
    }
    for (Keymap* m : {&normal_, &insert_, &command_}) {
        std::vector<std::vector<KeyEvent>> doomed;
        for (const auto& [lhs, action] : m->all()) {
            if (action.owner == owner) {
                doomed.push_back(lhs);
            }
        }
        for (const auto& lhs : doomed) {
            m->del(lhs);
        }
    }
}

bool ModalInput::unmap(Mode mode, std::string_view lhs) {
    Keymap* m = keymap(mode);
    return m && m->del(parse_keys(lhs, options_.leader));
}

} // namespace kr::ui
