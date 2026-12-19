#include "korin/ui/modal_input.h"

#include "korin/ui/key_notation.h"

namespace kr::ui {

namespace {
bool isConsoleToggle(const KeyEvent& ev) {
    return ev.mods == ModNone && (ev.key == U'`' || ev.key == U'~');
}
} // namespace

ModalInput::ModalInput(CommandRegistry& registry, InputOptions options)
    : m_registry(registry), m_options(options) {
}

Keymap* ModalInput::keymap(Mode mode) {
    switch (mode) {
    case Mode::Normal:
        return &m_normal;
    case Mode::Insert:
        return &m_insert;
    case Mode::Command:
        return &m_command;
    default:
        return nullptr;
    }
}

const Keymap* ModalInput::keymap(Mode mode) const {
    return const_cast<ModalInput*>(this)->keymap(mode);
}

void ModalInput::setMode(Mode m) {
    m_mode = m;
    m_seq.reset();
}

void ModalInput::setTextBuffer(TextBuffer* text) {
    if (m_text == text) {
        return;
    }
    m_seq.reset();
    m_text = text;
    if (m_text) {
        syncTextMode(m_text->state().mode);
    }
}

void ModalInput::syncTextMode(Mode mode) {
    if (!m_hostCommand && !m_consoleOpen && m_mode != mode) {
        setMode(mode);
    }
}

void ModalInput::setConsoleOpen(bool open) {
    m_consoleOpen = open;
    m_seq.reset();
    if (!open) {
        m_consoleIn.clear();
    }
}

void ModalInput::handle(const KeyEvent& ev, std::int64_t nowMs) {
    if (m_text) {
        syncTextMode(m_text->state().mode);
    }
    if (m_consoleOpen) {
        handleConsole(ev);
        return;
    }
    Keymap* map = keymap(m_mode);
    if (!map) {
        handleUnmapped(ev);
        return;
    }
    dispatch(m_seq.feed(*map, ev, nowMs, m_mode == Mode::Normal && (!m_text || !m_text->state().pending)));
}

void ModalInput::tick(std::int64_t nowMs) {
    if (Keymap* map = keymap(m_mode)) {
        dispatch(m_seq.timeout(*map, nowMs, m_options.timeoutMs));
    }
}

std::int64_t ModalInput::nextDeadline() const {
    return m_seq.deadline(m_options.timeoutMs);
}

void ModalInput::dispatch(const std::vector<KeyFeed>& feeds) {
    for (const auto& f : feeds) {
        switch (f.kind) {
        case KeyFeed::Kind::Matched:
            runAction(f.action, f.count);
            break;
        case KeyFeed::Kind::Unmapped:
            if (m_text && f.count > 0) {
                for (char digit : std::to_string(f.count)) {
                    handleUnmapped({static_cast<char32_t>(digit)});
                }
            }
            for (const auto& k : f.keys) {
                if (m_consoleOpen) {
                    handleConsole(k);
                } else {
                    handleUnmapped(k);
                }
            }
            break;
        case KeyFeed::Kind::Cancelled:
            if (m_text) {
                handleUnmapped({key::kEscape});
            }
            break;
        }
    }
}

void ModalInput::runAction(const KeyAction& action, int count) {
    if (action.fn) {
        CommandResult r = action.fn(count);
        if (!r.ok || !r.message.empty()) {
            m_message = std::move(r);
        }
        return;
    }
    // noremap: the right-hand side never goes through the keymaps again.
    for (const auto& k : action.keys) {
        if (m_consoleOpen) {
            handleConsole(k);
        } else {
            handleUnmapped(k);
        }
    }
}

void ModalInput::handleUnmapped(const KeyEvent& ev) {
    if (m_text && !m_hostCommand) {
        syncTextMode(m_text->state().mode);
        if (m_mode == Mode::Normal && !m_text->state().pending && ev == KeyEvent{U':'}) {
            m_cmdline.clear();
            m_hostCommand = true;
            setMode(Mode::Command);
        } else if (m_mode == Mode::Normal && !m_text->state().pending && isConsoleToggle(ev)) {
            setConsoleOpen(true);
        } else {
            const auto result = m_text->key(ev);
            if (!result.ok || !result.message.empty()) {
                m_message = result;
            } else {
                m_message = {};
            }
            syncTextMode(m_text->state().mode);
        }
        return;
    }
    switch (m_mode) {
    case Mode::Normal:
        if (ev.mods != ModNone) {
            return;
        }
        if (ev.key == U':') {
            m_cmdline.clear();
            m_hostCommand = true;
            setMode(Mode::Command);
        } else if (ev.key == U'i') {
            m_message = {};
            setMode(Mode::Insert);
        } else if (isConsoleToggle(ev)) {
            setConsoleOpen(true);
        }
        return;
    case Mode::Insert:
    case Mode::Visual:
    case Mode::VisualLine:
        if (ev == KeyEvent{key::kEscape}) {
            setMode(Mode::Normal);
        }
        return;
    case Mode::Command:
        if (ev == KeyEvent{key::kEnter}) {
            const std::string line = m_cmdline.text();
            m_cmdline.commit();
            m_hostCommand = false;
            setMode(Mode::Normal);
            execute(line);
        } else if (ev == KeyEvent{key::kEscape} || (ev == KeyEvent{key::kBackspace} && m_cmdline.empty())) {
            m_cmdline.clear();
            m_hostCommand = false;
            setMode(Mode::Normal);
        } else {
            m_cmdline.handle(ev);
        }
        return;
    }
}

bool ModalInput::paste(std::string_view utf8) {
    if (m_consoleOpen) {
        m_consoleIn.insert(utf8);
    } else if (m_mode == Mode::Command && m_hostCommand) {
        m_cmdline.insert(utf8);
    } else {
        return false;
    }
    return true;
}

void ModalInput::handleConsole(const KeyEvent& ev) {
    if (isConsoleToggle(ev) || ev == KeyEvent{key::kEscape}) {
        setConsoleOpen(false);
        return;
    }
    if (ev != KeyEvent{key::kEnter}) {
        m_consoleIn.handle(ev);
        return;
    }
    const std::string line = m_consoleIn.text();
    m_consoleIn.commit();
    if (line.find_first_not_of(" \t") == std::string::npos) {
        return;
    }
    print(line, ConsoleLine::Kind::Input);
    const CommandResult r = m_registry.run(line);
    if (!r.ok) {
        print(r.message, ConsoleLine::Kind::Error);
    } else if (!r.message.empty()) {
        print(r.message);
    }
}

void ModalInput::print(std::string text, ConsoleLine::Kind kind) {
    m_log.push_back({kind, std::move(text)});
    while (m_log.size() > m_options.consoleMaxLines) {
        m_log.pop_front();
    }
}

CommandResult ModalInput::execute(std::string_view line) {
    m_message = m_registry.run(line);
    return m_message;
}

void ModalInput::map(Mode mode, std::string_view lhs, std::string_view rhsKeys, std::string desc) {
    if (Keymap* m = keymap(mode)) {
        KeyAction a;
        a.keys = parseKeys(rhsKeys, m_options.leader);
        a.desc = std::move(desc);
        m->set(parseKeys(lhs, m_options.leader), std::move(a));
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
        m->set(parseKeys(lhs, m_options.leader), std::move(a));
    }
}

void ModalInput::map(Mode mode, std::string_view lhs, KeyAction action) {
    if (Keymap* m = keymap(mode)) {
        m->set(parseKeys(lhs, m_options.leader), std::move(action));
    }
}

void ModalInput::unmapOwnedBy(const void* owner) {
    if (!owner) {
        return;
    }
    for (Keymap* m : {&m_normal, &m_insert, &m_command}) {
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
    return m && m->del(parseKeys(lhs, m_options.leader));
}

} // namespace kr::ui
