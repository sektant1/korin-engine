vimkorin_module(editor SOURCES src/editor.cpp src/game_view.cpp)
target_link_libraries(vimkorin_editor PUBLIC vimkorin::core)
