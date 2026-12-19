# korin::ui_opengl3: GL 3.3 / GLES 3 renderer. No GL headers or libraries: the host passes its
# get_proc_address.
korin_ui_module(opengl3 SOURCES src/renderer.cpp)
target_link_libraries(korin_ui_opengl3 PUBLIC korin::ui)
