#include "korin/ui/editor.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/imgui/fields.h"
#include "korin/ui/imgui/inspector.h"
#include "korin/ui/imgui/panel.h"
#include "korin/ui/key_notation.h"
#include "korin/ui/workspace.h"

#include <imgui.h>

#include <cmath>
#include <doctest/doctest.h>
#include <string>

using namespace kr::ui;

namespace {

// A headless ImGui: no renderer, textures "handled" (ignored).
struct Context {
    Context() {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.IniFilename = nullptr;
        io.DisplaySize = {1280, 600};
        io.DeltaTime = 1.0f / 60.0f;
        imgui::add_font();
    }

    ~Context() { ImGui::DestroyContext(); }
};

struct Frame {
    Theme theme;
    CellMetrics m = make_cell_metrics(theme, 1, 0.6f, 1.02f, 0.3f);
    DrawList windows, overlays;

    void run(Workspace& ws, float scale = 1.0f) {
        windows.clear();
        overlays.clear();
        Canvas a(theme, m, windows), b(theme, m, overlays);
        ws.frame(a, b, 1280, 600);
        ImGui::NewFrame();
        imgui::submit_panels(scale);
        ImGui::Render();
    }
};

} // namespace

TEST_CASE("fields: bounds choices and typed lists survive commit and undo") {
    using namespace imgui;
    InspectorModel m;
    Inspection live{"Scene",
                    {{"A", "n", 2},
                     {"A", "axis", Vec2{1, 2}},
                     {"A", "pos", Vec3{1, 2, 3}},
                     {"A", "rgba", Vec4{1, 0, 0, 1}},
                     {"A", "ref", std::uint64_t{4}},
                     {"A", "list", ScalarList{1, 2}}}};
    auto& fields = live.fields;
    fields[0].range = Range{1, 5};
    fields[3].kind = FieldKind::color;
    fields[4].kind = FieldKind::asset;
    fields[4].choices = {{4, "a"}, {9, "b"}};
    m.describe = [&](auto) { return live; };
    m.apply = [&](auto, const Changes& changes) {
        for (auto& f : fields) {
            if (changes.contains(f.path())) {
                f.value = changes.at(f.path());
            }
        }
        return CommandResult{};
    };
    m.edit(1, fields[0], 6);
    CHECK_FALSE(m.commit(1).ok);
    m.edit(1, fields[0], 3);
    m.edit(1, fields[4], std::uint64_t{7});
    CHECK_FALSE(m.commit(1).ok);
    m.edit(1, fields[4], std::uint64_t{9});
    m.edit(1, fields[5], ScalarList{3, 4, 5});
    m.edit(1, fields[3], Vec4{2, 1, 1, 1});
    CHECK_FALSE(m.commit(1).ok);
    m.edit(1, fields[3], Vec4{0, 1, 1, 1});
    REQUIRE(m.commit(1).ok);
    CHECK(std::get<ScalarList>(fields[5].value).size() == 3);
    REQUIRE(m.undo().ok);
    CHECK(std::get<ScalarList>(fields[5].value).size() == 2);
    CHECK(std::get<int>(fields[0].value) == 2);
}

TEST_CASE("fields: keyboard steps vector components and skips read-only custom edits") {
    Context ctx;
    Frame frame;
    Workspace ws;
    auto m = std::make_shared<imgui::InspectorModel>();
    imgui::Inspection live{"Test", {{"A", "pos", imgui::Vec3{}}, {"A", "lock", 1}}};
    live.fields[1].read_only = true;
    live.fields[1].custom = [](auto& v) {
        v = 2;
        ImGui::TextUnformatted("lock");
        return true;
    };
    m->selection = [] { return 1; };
    m->describe = [&](auto) { return live; };
    m->apply = [&](auto, const auto& changes) {
        CHECK(changes.size() == 1);
        CHECK(std::get<imgui::Vec3>(changes.at("A.pos"))[1] == 0.1f);
        return CommandResult{};
    };
    REQUIRE(ws.open(std::make_shared<imgui::Inspector>(m)).ok);
    frame.run(ws);
    for (auto k : parse_keys("]l")) {
        ws.key(k, 0);
    }
    CHECK(m->pending(1) == 1);
    REQUIRE(m->commit(1).ok);
}

TEST_CASE("history: one atomic step validates the live entity and retains rejected steps") {
    imgui::InspectorModel m;
    imgui::Field x{"T", "x", 1.f}, y{"T", "y", false};
    m.describe = [&](auto) { return imgui::Inspection{"Object", {x, y}}; };
    bool fail = false;
    m.apply = [&](auto, const imgui::Changes& changes) {
        if (fail) {
            return CommandResult{false, "failed"};
        }
        if (changes.contains("T.x")) {
            x.value = std::min(10.f, std::get<float>(changes.at("T.x")));
        }
        if (changes.contains("T.y")) {
            y.value = changes.at("T.y");
        }
        return CommandResult{};
    };
    m.edit(1, x, 11.f);
    m.edit(1, y, true);
    REQUIRE(m.commit(1).ok);
    x.value = 8.f;
    CHECK_FALSE(m.undo().ok);
    x.value = 10.f;
    fail = true;
    CHECK_FALSE(m.undo().ok);
    fail = false;
    m.edit(1, x, 5.f);
    CHECK_FALSE(m.undo().ok);
    m.revert(1);
    REQUIRE(m.undo().ok);
    CHECK(std::get<float>(x.value) == 1.f);
    CHECK_FALSE(std::get<bool>(y.value));
    REQUIRE(m.redo().ok);
    CHECK(std::get<float>(x.value) == 10.f);
    REQUIRE(m.undo().ok);
    for (int i = 0; i < 101; ++i) {
        m.edit(1, y, !std::get<bool>(y.value));
        REQUIRE(m.commit(1).ok);
    }
    CHECK_FALSE(m.redo().ok);
    for (int i = 0; i < 100; ++i) {
        REQUIRE(m.undo().ok);
    }
    CHECK_FALSE(m.undo().ok);
}

TEST_CASE("history: scene rebinding and host commands isolate local changes") {
    Editor ed;
    imgui::Field f{"A", "visible", false};
    imgui::attach_inspector(
        ed,
        [&](auto) { return imgui::Inspection{"A", {f}}; },
        [&](auto, const imgui::Changes& changes) {
            f.value = changes.at(f.path());
            return CommandResult{};
        });
    int host = 0;
    REQUIRE(ed.set_history({[&] {
                                --host;
                                return CommandResult{};
                            },
                            [&] {
                                ++host;
                                return CommandResult{};
                            }})
                .ok);
    REQUIRE(ed.commands().run("Undo").ok);
    CHECK(host == -1);
    REQUIRE(ed.commands().run("Redo").ok);
    CHECK(host == 0);
    REQUIRE(ed.set_history({}).ok);
    CHECK_FALSE(ed.commands().run("Undo").ok);
}

TEST_CASE("history: resetting history inside apply cannot transfer steps to a new binding") {
    imgui::InspectorModel m;
    imgui::Field f{"A", "flag", false};
    bool reset = true;
    m.describe = [&](auto) { return imgui::Inspection{"A", {f}}; };
    m.apply = [&](auto, const imgui::Changes& changes) {
        f.value = changes.at(f.path());
        if (reset) {
            m.reset_history(true, true);
        }
        return CommandResult{};
    };
    m.edit(1, f, true);
    REQUIRE(m.commit(1).ok);
    REQUIRE_FALSE(m.undo().ok);
    reset = false;
    m.edit(1, f, false);
    REQUIRE(m.commit(1).ok);
    reset = true;
    REQUIRE(m.undo().ok);
    CHECK_FALSE(m.redo().ok);
}

TEST_CASE("history: scene replacement abandons active text with the same path and ID") {
    Context ctx;
    Frame frame;
    Workspace ws;
    auto m = std::make_shared<imgui::InspectorModel>();
    std::string name = "Old";
    m->selection = [] { return 1; };
    m->describe = [&](auto) { return imgui::Inspection{name, {{"A", "name", name}}}; };
    m->apply = [&](auto, const imgui::Changes&) { return CommandResult{}; };
    REQUIRE(ws.open(std::make_shared<imgui::Inspector>(m)).ok);
    frame.run(ws);
    for (auto k : parse_keys("<CR>Draft")) {
        ws.key(k, 0);
        frame.run(ws);
    }
    REQUIRE(m->pending(1) == 1);
    name = "New";
    m->reset_history(true, true);
    frame.run(ws);
    ws.key(KeyEvent{U'Z'}, 0);
    frame.run(ws);
    frame.run(ws);
    CHECK(m->pending(1) == 0);
}

TEST_CASE("history: reattaching inspector updates live and hidden panels") {
    Context ctx;
    Frame frame;
    Editor ed;
    ed.set_scene({[] { return std::vector<SceneNode>{{1, "A"}}; }, [] { return 1; }});
    ed.set_game_texture(1, 800, 600);
    int old = 0, next = 0;
    auto bind = [&](int& writes) {
        imgui::attach_inspector(
            ed,
            [](auto) { return imgui::Inspection{"A", {{"A", "flag", false}}}; },
            [&](auto, const imgui::Changes&) {
                ++writes;
                return CommandResult{};
            });
    };
    bind(old);
    REQUIRE(ed.commands().run("Inspector").ok);
    frame.run(ed);
    ed.key(KeyEvent{U'l'}, 0);
    REQUIRE(ed.show_workspace_tab("Editor").ok);
    bind(next);
    REQUIRE(ed.commands().run("Inspector").ok);
    frame.run(ed);
    for (auto k : parse_keys(":w<CR>l:w<CR>")) {
        ed.key(k, 0);
        frame.run(ed);
    }
    CHECK(old == 0);
    CHECK(next == 1);
}

TEST_CASE("editor integration: applying an inspector edit refreshes the scene and panel input stays out of "
          "the game") {
    Context ctx;
    Editor editor;
    std::string name = "Player";
    editor.set_scene({[&] { return std::vector<SceneNode>{{7, name}}; }});
    editor.set_game_texture(1, 800, 600);
    editor.game_view().set_playing(true);
    imgui::attach_inspector(
        editor,
        [&](std::uint64_t id) {
            CHECK(id == 7);
            return imgui::Inspection{name, {{"Entity", "name", name}}};
        },
        [&](std::uint64_t, const imgui::Changes& changes) {
            name = std::get<std::string>(changes.at("Entity.name"));
            return CommandResult{};
        });
    REQUIRE(editor.commands().run("Hierarchy").ok);
    editor.process_event(KeyEvent{key::enter}, 0);
    REQUIRE(editor.commands().run("Inspector").ok);
    Frame frame;
    frame.run(editor);
    const auto r = editor.views().back().px;
    CHECK(editor.process_event(MouseEvent{MouseEvent::Kind::move, r.x + 1, r.y + 1}, 0) ==
          InputTarget::panel);
    for (auto k : parse_keys("<CR>Hero<CR>:w<CR>")) {
        editor.process_event(k, 0);
        frame.run(editor);
    }
    CHECK(editor.hierarchy().view().items.front().name == "Hero");
    REQUIRE(editor.commands().run("Undo").ok);
    CHECK(name == "Player");
    editor.set_scene({});
    CHECK_FALSE(editor.commands().run("Redo").ok);
}

TEST_CASE("inspector: editing text keeps the first character and routes write after Enter") {
    Context ctx;
    Workspace ws;
    Frame frame;
    std::string name = "Player";
    auto model = std::make_shared<imgui::InspectorModel>();
    model->selection = [] { return 1; };
    model->describe = [&](std::uint64_t) { return imgui::Inspection{name, {{"Entity", "name", name}}}; };
    model->apply = [&](std::uint64_t, const imgui::Changes& changes) {
        name = std::get<std::string>(changes.at("Entity.name"));
        return CommandResult{};
    };
    REQUIRE(ws.open(std::make_shared<imgui::Inspector>(model)).ok);
    frame.run(ws);
    bool chrome = false;
    for (const auto& cmd : frame.windows.cmds) {
        if (const auto* fill = std::get_if<FillCmd>(&cmd); fill && fill->rect == ws.views().front().px) {
            chrome |= fill->color == Token::chrome;
        }
    }
    CHECK(chrome);
    for (auto k : parse_keys("<CR>Hero<CR>:w<CR>")) {
        ws.key(k, 0);
        frame.run(ws);
    }
    CHECK(name == "Hero");
}

TEST_CASE("inspector: selection isolates drafts and write applies only the current entity") {
    Context ctx;
    Workspace ws;
    Frame frame;
    std::uint64_t selected = 1;
    std::map<std::uint64_t, float> positions{{1, 0}, {2, 5}};
    auto model = std::make_shared<imgui::InspectorModel>();
    model->selection = [&] { return selected; };
    model->describe = [&](std::uint64_t id) {
        return imgui::Inspection{"Object", {{"Transform", "x", positions.at(id), "m", 1}}};
    };
    bool reject = false;
    model->apply = [&](std::uint64_t id, const imgui::Changes& changes) {
        if (reject) {
            return CommandResult{false, "locked"};
        }
        positions[id] = std::get<float>(changes.at("Transform.x"));
        return CommandResult{};
    };
    auto panel = std::make_shared<imgui::Inspector>(model);
    REQUIRE(ws.open(panel).ok);
    auto type = [&](std::string_view keys) {
        for (auto k : parse_keys(keys)) {
            ws.key(k, 0);
        }
        frame.run(ws);
    };
    frame.run(ws);
    type("l");
    CHECK(positions.at(1) == 0.f);
    CHECK(model->pending(1) == 1);
    selected = 2;
    frame.run(ws);
    type("h");
    type("u");
    CHECK(model->pending(2) == 0);
    CHECK(model->pending(1) == 1);
    type("l");
    type(":w<CR>");
    CHECK(positions.at(2) == 6.f);
    CHECK(positions.at(1) == 0.f);
    selected = 1;
    reject = true;
    CHECK_FALSE(ws.commands().run("w").ok);
    CHECK(model->pending(1) == 1);
    reject = false;
    REQUIRE(ws.commands().run("w").ok);
    CHECK(positions.at(1) == 1.f);
    CHECK(model->pending(1) == 0);
}

TEST_CASE("imgui: the theme gives flat, square widgets in palette colors at the grid size") {
    Context ctx;
    const Theme th;
    const auto m = make_cell_metrics(th, 2, 0.6f, 1.02f, 0.3f);
    imgui::apply_theme(th, m, /*linear=*/false, /*px_per_unit=*/2.0f);
    const ImGuiStyle& s = ImGui::GetStyle();
    CHECK(s.FrameRounding == 0.0f);
    CHECK(s.WindowRounding == 0.0f);
    CHECK_FALSE(s.AntiAliasedLines);
    CHECK(s.FontSizeBase > static_cast<float>(m.grid.px_size) / 2.0f); // em size, see below
    CHECK(s.WindowPadding.x == doctest::Approx(static_cast<float>(m.cell_w()) / 2.0f));
    const Rgb8 text = th[Token::text];
    CHECK(s.Colors[ImGuiCol_Text].x == doctest::Approx(text.r / 255.0f));
    CHECK(s.Colors[ImGuiCol_ModalWindowDimBg].w == 0.0f); // no dimming

    imgui::apply_theme(th, m, /*linear=*/true, 2.0f);
    CHECK(ImGui::GetStyle().Colors[ImGuiCol_Text].x == doctest::Approx(to_linear(text).r));
}

TEST_CASE("imgui: a panel's ImGui window covers its vim-korin window, in ImGui units") {
    Context ctx;
    Workspace ws;
    ImVec2 pos{-1, -1}, size{-1, -1};
    auto panel = std::make_shared<imgui::Panel>("inspector", [&] {
        pos = ImGui::GetWindowPos();
        size = ImGui::GetWindowSize();
    });
    REQUIRE(ws.open(panel).ok);
    Frame f;
    f.run(ws, 2.0f);
    const Rect r = panel->rect();
    REQUIRE_FALSE(r.empty());
    // ImGui keeps window sizes in whole units: half a unit off at 2x is the most.
    const auto near = [](float got, int px) { return std::abs(got - static_cast<float>(px) / 2.0f) <= 0.5f; };
    CHECK(near(pos.x, r.x));
    CHECK(near(pos.y, r.y));
    CHECK(near(size.x, r.w));
    CHECK(near(size.y, r.h));

    // Closed: no window, no ui call.
    REQUIRE(ws.input().execute("close").ok);
    pos = {-1, -1};
    f.run(ws, 2.0f);
    CHECK(pos.x == -1.0f);
}

TEST_CASE("imgui: keys reach a focused field and window keys stay with the editor") {
    Context ctx;
    Workspace ws;
    std::string name = "Player";
    char buf[64] = "Player";
    bool focus_field = true;
    auto panel = std::make_shared<imgui::Panel>("inspector", [&] {
        if (focus_field) {
            ImGui::SetKeyboardFocusHere();
            focus_field = false;
        }
        if (ImGui::InputText("name", buf, sizeof buf)) {
            name = buf;
        }
    });
    REQUIRE(ws.open(panel).ok);
    Frame f;
    f.run(ws);
    f.run(ws); // the field is active now
    for (const auto& k : parse_keys("<Right><BS><BS>1:")) {
        CHECK(ws.key(k, 0));
        f.run(ws);
        f.run(ws);
    }
    CHECK(name == "Play1:"); // `:` is text while typing
    CHECK(ws.input().mode() == Mode::normal);

    CHECK(ws.key(KeyEvent{key::escape}, 0)); // stop editing
    for (int i = 0; i < 3; ++i) {
        f.run(ws);
    }
    CHECK_FALSE(ImGui::GetIO().WantTextInput);
    CHECK(ws.key(KeyEvent{U':'}, 0));
    CHECK(ws.input().mode() == Mode::command);
    ws.key(KeyEvent{key::escape}, 0);

    const WindowId at = ws.focused_window();
    for (const auto& k : parse_keys("<C-w>p")) {
        ws.key(k, 0);
    }
    CHECK(ws.focused_window() != at);
    f.run(ws);
    f.run(ws);
    CHECK_FALSE(panel->focused());
}

TEST_CASE("imgui: send_key presses and releases named keys and types printable ones") {
    Context ctx;
    CHECK(imgui::send_key(KeyEvent{key::tab}));
    CHECK(imgui::send_key(KeyEvent{U'a', mod_ctrl}));
    CHECK(imgui::send_key(KeyEvent{U'é'})); // a character with no ImGuiKey
    CHECK_FALSE(imgui::send_key(KeyEvent{U'é', mod_ctrl}));
}

TEST_CASE("imgui: text in panels has the grid's advance (same font, same em size)") {
    Context ctx;
    const Theme th;
    FontAtlas atlas;
    const CellMetrics m = measure_cell_metrics(atlas, th, 1);
    imgui::apply_theme(th, m, false, 1.0f);
    ImGui::NewFrame();
    ImGui::Begin("probe");
    const float ten = ImGui::CalcTextSize("MMMMMMMMMM").x;
    ImGui::End();
    ImGui::Render();
    CHECK(std::abs(ten / 10.0f - static_cast<float>(m.grid.advance)) <= 0.5f);
}

namespace {
struct Thing {
    std::string name;
    float speed = 1.f;
    int layer = 0;
    imgui::Vec3 position{};
    bool visible = true;
};
} // namespace

TEST_CASE("typed fields: one commit per change set, no partial writes, undo and redo") {
    std::map<std::uint64_t, Thing> world{{1, {"Player"}}};
    int writes = 0;
    bool refuse = false;
    imgui::Fields<Thing> fields;
    fields.get = [&](std::uint64_t id) -> std::optional<Thing> {
        auto it = world.find(id);
        return it == world.end() ? std::nullopt : std::optional<Thing>(it->second);
    };
    fields.commit = [&](std::uint64_t id, const Thing& next) {
        if (refuse) {
            return CommandResult{false, "engine refused"};
        }
        ++writes;
        world.at(id) = next;
        return CommandResult{};
    };
    fields.title = [](const Thing& t) { return t.name; };
    REQUIRE(fields.bind("Motion.speed", &Thing::speed, {.range = imgui::Range{0, 10}}).ok);
    REQUIRE(fields.bind("Render.layer", &Thing::layer).ok);
    REQUIRE(fields.bind("Transform.position", &Thing::position).ok);
    REQUIRE(fields.bind("Render.visible", &Thing::visible, {.read_only = true}).ok);
    CHECK_FALSE(fields.bind("Render.layer", &Thing::layer).ok);
    CHECK_FALSE(fields.bind("layer", &Thing::layer).ok);

    const auto shown = fields.describe(1);
    CHECK(shown.title == "Player");
    REQUIRE(shown.fields.size() == 4);
    CHECK(shown.fields[1].path() == "Render.layer");
    CHECK(fields.describe(9).fields.empty());

    imgui::InspectorModel m;
    m.describe = fields.describe_fn();
    m.apply = fields.apply_fn();
    m.edit(1, shown.fields[0], 4.f);
    m.edit(1, shown.fields[1], 3);
    m.edit(1, shown.fields[2], imgui::Vec3{1, 2, 3});
    REQUIRE(m.commit(1).ok);
    CHECK(writes == 1);
    CHECK(world.at(1).speed == 4.f);
    CHECK(world.at(1).layer == 3);
    CHECK(world.at(1).position == imgui::Vec3{1, 2, 3});

    // invalid values, wrong types, unknown and read-only fields write nothing
    CHECK_FALSE(fields.apply(1, {{"Motion.speed", 2.f}, {"Render.layer", 1.f}}).ok);
    CHECK_FALSE(fields.apply(1, {{"Render.layer", 5}, {"Motion.speed", 99.f}}).ok);
    CHECK_FALSE(fields.apply(1, {{"Motion.nope", 1.f}}).ok);
    CHECK_FALSE(fields.apply(1, {{"Render.visible", false}}).ok);
    CHECK_FALSE(fields.apply(7, {{"Render.layer", 5}}).ok);
    refuse = true;
    CHECK_FALSE(fields.apply(1, {{"Render.layer", 5}}).ok);
    refuse = false;
    CHECK(writes == 1);
    CHECK(world.at(1).layer == 3);

    REQUIRE(m.undo().ok);
    CHECK(writes == 2);
    CHECK(world.at(1).speed == 1.f);
    CHECK(world.at(1).layer == 0);
    REQUIRE(m.redo().ok);
    CHECK(writes == 3);
    CHECK(world.at(1).position == imgui::Vec3{1, 2, 3});

    world.erase(1);
    CHECK_FALSE(m.undo().ok);
    CHECK(writes == 3);
}

TEST_CASE("inspector: a vector takes one row per axis and j/k walk the axes") {
    Context ctx;
    Workspace ws;
    Frame frame;
    imgui::Inspection live{"Test", {{"A", "pos", imgui::Vec3{}}, {"A", "speed", 1.0f}}};
    auto m = std::make_shared<imgui::InspectorModel>();
    m->selection = [] { return 1; };
    m->describe = [&](auto) { return live; };
    imgui::Changes applied;
    m->apply = [&](auto, const imgui::Changes& changes) {
        applied = changes;
        return CommandResult{};
    };
    REQUIRE(ws.open(std::make_shared<imgui::Inspector>(m)).ok);
    frame.run(ws);
    auto type = [&](std::string_view keys) {
        for (auto k : parse_keys(keys)) {
            ws.key(k, 0);
            frame.run(ws);
        }
    };
    type("jjl"); // pos z
    type("j");   // speed: past the last axis
    type("l");
    REQUIRE(m->commit(1).ok);
    CHECK(std::get<imgui::Vec3>(applied.at("A.pos")) == imgui::Vec3{0, 0, 0.1f});
    CHECK(std::get<float>(applied.at("A.speed")) == doctest::Approx(1.1f));
    type("kkl"); // back up to pos y
    REQUIRE(m->commit(1).ok);
    CHECK(std::get<imgui::Vec3>(applied.at("A.pos")) == imgui::Vec3{0, 0.1f, 0});
}

TEST_CASE("inspector: Enter types a number into the cursor row") {
    Context ctx;
    Workspace ws;
    Frame frame;
    float x = 0;
    auto m = std::make_shared<imgui::InspectorModel>();
    m->selection = [] { return 1; };
    m->describe = [&](auto) { return imgui::Inspection{"Object", {{"Transform", "x", x, "m"}}}; };
    m->apply = [&](auto, const imgui::Changes& changes) {
        x = std::get<float>(changes.at("Transform.x"));
        return CommandResult{};
    };
    REQUIRE(ws.open(std::make_shared<imgui::Inspector>(m)).ok);
    frame.run(ws);
    for (auto k : parse_keys("<CR>2.5<CR>:w<CR>")) {
        ws.key(k, 0);
        frame.run(ws);
        frame.run(ws);
    }
    CHECK(x == doctest::Approx(2.5f));
}
