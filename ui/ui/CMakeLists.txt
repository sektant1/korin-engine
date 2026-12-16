add_library(ui STATIC
    src/theme.cpp
)
target_include_directories(ui PUBLIC include)
target_link_libraries(ui PRIVATE vimui_warnings)
