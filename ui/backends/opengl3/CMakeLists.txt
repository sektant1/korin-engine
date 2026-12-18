# No GL headers or libraries: the host passes its get_proc_address.
vimkorin_module(opengl3 SOURCES src/renderer.cpp)
target_link_libraries(vimkorin_opengl3 PUBLIC vimkorin::core)
