# korin::ui_editor: the Editor facade (one start() call, events in, draw lists out) and the game view.
korin_ui_module(editor SOURCES src/editor.cpp src/game_view.cpp)
target_link_libraries(korin_ui_editor PUBLIC korin::ui)
