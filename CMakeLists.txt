cmake_minimum_required(VERSION 3.16)
project(XSYStudio LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8 /W3)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------- cœur (sans interface, testable partout)
add_library(miniz STATIC third_party/miniz/miniz.c third_party/miniz/miniz_tdef.c third_party/miniz/miniz_tinfl.c third_party/miniz/miniz_zip.c)
target_include_directories(miniz PUBLIC third_party/miniz)
add_library(xsycore STATIC
  src/core/xml.cpp src/core/types.cpp src/core/document.cpp src/core/formula.cpp src/core/sheet.cpp src/core/project.cpp src/core/ladder.cpp src/core/sfc.cpp src/core/codesearch.cpp src/core/complete.cpp)
target_include_directories(xsycore PUBLIC src/core)
target_link_libraries(xsycore PUBLIC miniz)

# ---------------------------------------------------------------- tests
add_executable(xsy_tests tests/core_tests.cpp)
target_link_libraries(xsy_tests PRIVATE xsycore)
enable_testing()
add_test(NAME core COMMAND xsy_tests ${CMAKE_SOURCE_DIR}/tests/fixtures/variables.XSY ${CMAKE_SOURCE_DIR}/tests/fixtures/projet.XEF)

# ---------------------------------------------------------------- polices intégrées
include(cmake/embed_fonts.cmake)
set(FONTS_C ${CMAKE_BINARY_DIR}/fonts_embedded.c)
embed_font(${FONTS_C}
  font_sans_regular=${CMAKE_SOURCE_DIR}/resources/fonts/IBMPlexSans-Regular.ttf
  font_sans_semibold=${CMAKE_SOURCE_DIR}/resources/fonts/IBMPlexSans-SemiBold.ttf
  font_mono_regular=${CMAKE_SOURCE_DIR}/resources/fonts/IBMPlexMono-Regular.ttf)

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/third_party/imgui)
set(IMGUI_SRC ${CMAKE_SOURCE_DIR}/third_party/texteditor/TextEditor.cpp ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp)

# ---------------------------------------------------------------- application
if(WIN32)
  enable_language(RC)
  add_executable(XSYStudio WIN32 src/app/app.cpp src/app/main_win32.cpp src/app/app.rc ${FONTS_C} ${IMGUI_SRC}
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp)
  target_link_libraries(XSYStudio PRIVATE xsycore d3d11 dxgi d3dcompiler dwmapi comdlg32 shell32 ole32 imm32)
  target_compile_definitions(XSYStudio PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  if(MINGW)
    target_link_options(XSYStudio PRIVATE -municode -static -static-libgcc -static-libstdc++)
    target_link_options(xsy_tests PRIVATE -static -static-libgcc -static-libstdc++)
  endif()
else()
  find_package(SDL2 REQUIRED)
  find_package(OpenGL REQUIRED)
  add_executable(XSYStudio src/app/app.cpp src/app/main_sdl.cpp ${FONTS_C} ${IMGUI_SRC}
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
  target_link_libraries(XSYStudio PRIVATE xsycore SDL2::SDL2 OpenGL::GL ${CMAKE_DL_LIBS})
endif()
target_include_directories(XSYStudio PRIVATE ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMGUI_DIR}/misc/cpp src third_party/texteditor)
