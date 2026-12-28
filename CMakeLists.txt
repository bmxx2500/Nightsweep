cmake_minimum_required(VERSION 3.24)
project(Nightsweep VERSION 1.10.0 LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # one exe, no extra installs
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_compile_options(/utf-8 /EHsc /MP)

set(IM third_party/imgui)
add_library(imgui STATIC ${IM}/imgui.cpp ${IM}/imgui_draw.cpp ${IM}/imgui_tables.cpp ${IM}/imgui_widgets.cpp
  ${IM}/backends/imgui_impl_win32.cpp ${IM}/backends/imgui_impl_dx11.cpp)
target_include_directories(imgui PUBLIC ${IM} ${IM}/backends)
target_link_libraries(imgui PUBLIC d3d11 dxgi d3dcompiler dwmapi)

add_library(core STATIC
  src/core/util.cpp
  src/core/clean.cpp
  src/core/storage.cpp
  src/core/games.cpp
  src/core/startup.cpp
  src/core/tweaks.cpp
  src/core/sysinfo.cpp
  src/core/history.cpp
  src/core/important.cpp
  src/core/parts.cpp
  src/core/debloat.cpp
  src/core/laptop.cpp
  src/core/misc.cpp
  src/core/tools.cpp
  src/core/discord.cpp
  src/core/usb.cpp)
target_include_directories(core PUBLIC src/core)
target_compile_options(core PRIVATE /W4)
target_link_libraries(core PUBLIC shell32 ole32 advapi32 user32 powrprof bcrypt shlwapi dxgi windowsapp iphlpapi wbemuuid oleaut32 cfgmgr32)

add_library(wallpaper STATIC
  src/wallpaper/painter.cpp
  src/wallpaper/media.cpp
  src/wallpaper/library.cpp
  src/wallpaper/online.cpp
  src/wallpaper/trailers.cpp
  src/wallpaper/wallpaper.cpp)
target_include_directories(wallpaper PUBLIC src/wallpaper)
target_compile_options(wallpaper PRIVATE /W4)
target_link_libraries(wallpaper PUBLIC core d3d11 d3dcompiler windowscodecs mfuuid winhttp)

add_executable(Nightsweep WIN32
  src/app/main.cpp
  src/app/app.cpp
  src/app/pages.cpp
  src/app/widgets.cpp
  src/app/pages/page_overview.cpp
  src/app/pages/page_cleanup.cpp
  src/app/pages/page_storage.cpp
  src/app/pages/page_usb.cpp
  src/app/pages/page_games.cpp
  src/app/pages/page_startup.cpp
  src/app/pages/page_boost.cpp
  src/app/pages/page_system.cpp
  src/app/pages/page_logs.cpp
  src/app/pages/page_upgrades.cpp
  src/app/pages/page_debloat.cpp
  src/app/pages/page_misc.cpp
  src/app/pages/page_discord.cpp
  res/app.rc)
target_compile_options(Nightsweep PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4>)
target_link_libraries(Nightsweep PRIVATE core wallpaper imgui windowscodecs)
target_link_options(Nightsweep PRIVATE /MANIFEST:NO)

add_executable(tests tests/tests.cpp)
target_link_libraries(tests PRIVATE core wallpaper)

option(SHOTS "Developer option: lets the app save pictures of its pages" OFF)
if(SHOTS)
  target_compile_definitions(Nightsweep PRIVATE NIGHTSWEEP_SHOTS)
endif()
