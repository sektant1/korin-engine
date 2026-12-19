# third_party

- `stb/stb_image_write.h` — v1.19, public domain / MIT (Sean Barrett). Compiled into
  `korin::ui_app` for PNG screenshots.

Fonts live in `assets/fonts/`: JetBrains Mono NL v2.304 (Regular, Bold), SIL OFL 1.1,
see `assets/fonts/OFL.txt`. Both faces are embedded into `korin::ui` at build
time (like Dear ImGui's default font). The NL ("no ligatures") cut is used so ligatures are off at
the font level as well as in the renderer (which uses no shaper).
