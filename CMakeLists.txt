cmake_minimum_required(VERSION 3.16)
project(GunRoute LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# SDL2
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(SDL2 QUIET sdl2)
endif()
if(SDL2_FOUND AND (NOT DEFINED SDL2_INCLUDE_DIR OR "${SDL2_INCLUDE_DIR}" STREQUAL ""))
  list(GET SDL2_INCLUDE_DIRS 0 SDL2_INCLUDE_DIR)
endif()
if(NOT SDL2_FOUND)
  find_path(SDL2_INCLUDE_DIR SDL.h PATH_SUFFIXES SDL2
    HINTS "${SDL2_DIR}/include" "D:/Master/tools/sdl2/SDL2-2.30.10/x86_64-w64-mingw32/include" "C:/msys64/mingw64/include" "/mingw64/include"
    "${SDL2_DIR}" "D:/Master/tools/sdl2/SDL2-2.30.10/x86_64-w64-mingw32" "C:/msys64/mingw64" "/mingw64")
  find_library(SDL2_LIBRARY NAMES SDL2 SDL2-static
    HINTS "${SDL2_DIR}/lib" "D:/Master/tools/sdl2/SDL2-2.30.10/x86_64-w64-mingw32/lib" "C:/msys64/mingw64/lib" "/mingw64/lib")
  find_library(SDL2_LIBRARY_MAIN NAMES SDL2main
    HINTS "${SDL2_DIR}/lib" "D:/Master/tools/sdl2/SDL2-2.30.10/x86_64-w64-mingw32/lib" "C:/msys64/mingw64/lib" "/mingw64/lib")
  if(SDL2_INCLUDE_DIR AND SDL2_LIBRARY)
    set(SDL2_FOUND TRUE)
    # find_path already returns the directory containing SDL.h (<prefix>/include/SDL2).
    set(SDL2_INCLUDE_DIRS "${SDL2_INCLUDE_DIR}")
    set(SDL2_LIBRARIES "${SDL2_LIBRARY}")
  endif()
endif()

# Unified name for the SDL2main library (file path), if not already a target.
if(NOT TARGET SDL2::SDL2main)
  if(DEFINED SDL2MAIN_LIBRARY AND NOT "${SDL2MAIN_LIBRARY}" STREQUAL "")
    set(SDL2_MAIN_LIB "${SDL2MAIN_LIBRARY}")
  elseif(DEFINED SDL2_LIBRARY_MAIN AND NOT "${SDL2_LIBRARY_MAIN}" STREQUAL "")
    set(SDL2_MAIN_LIB "${SDL2_LIBRARY_MAIN}")
  endif()
endif()

# Remove SDL2main from link list on macOS (Homebrew SDL2 has no SDL2main there)
if(APPLE)
  list(REMOVE_ITEM SDL2_LIBRARIES SDL2main)
  string(REPLACE "-lSDL2main" "" SDL2_LIBRARIES "${SDL2_LIBRARIES}")
endif()

# NanoVG (vendored)
set(NANOVG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nanovg")

add_executable(GunRoute
  src/util.cpp
  src/socks.cpp
    src/upnp.cpp
  src/torcontrol.cpp
  src/geo.cpp
  src/proxypool.cpp
  src/router.cpp
  src/app.cpp
  src/gl_loader.cpp
  src/ui.cpp
  src/main.cpp
  ${NANOVG_DIR}/nanovg.c
)

target_include_directories(GunRoute PRIVATE
  src
  ${NANOVG_DIR}
  ${SDL2_INCLUDE_DIRS}
  ${SDL2_INCLUDE_DIR}
)
if(APPLE)
  target_compile_definitions(GunRoute PRIVATE GL_SILENCE_DEPRECATION)
endif()

if(WIN32)
  target_compile_definitions(GunRoute PRIVATE UNICODE _UNICODE)
  enable_language(RC)
  target_sources(GunRoute PRIVATE src/resources.rc)
  if(MINGW)
    target_link_options(GunRoute PRIVATE -mwindows -static-libgcc -static-libstdc++)
    if(TARGET SDL2::SDL2main)
      # SDL2::SDL2main already carries SDL2::SDL2 and WinMain handling.
      target_link_libraries(GunRoute PRIVATE
        ${SDL2_LIBRARIES}
        opengl32 ws2_32 winhttp wininet shell32 shlwapi advapi32 iphlpapi ole32 user32
      )
    else()
      target_link_libraries(GunRoute PRIVATE
        "-Wl,--whole-archive" ${SDL2_MAIN_LIB} "-Wl,--no-whole-archive"
        ${SDL2_LIBRARIES}
        opengl32 ws2_32 winhttp wininet shell32 shlwapi advapi32 iphlpapi ole32 user32
      )
    endif()
  else()
    target_link_libraries(GunRoute PRIVATE
      ${SDL2_LIBRARIES} ${SDL2_LIBRARY}
      opengl32 ws2_32 winhttp wininet shell32 shlwapi advapi32 iphlpapi ole32 user32
    )
  endif()
elseif(APPLE)
  find_package(CURL REQUIRED)
  target_link_libraries(GunRoute PRIVATE ${SDL2_LIBRARIES} ${SDL2_LIBRARY} ${CURL_LIBRARIES} "-framework OpenGL" "-framework CoreFoundation")
  target_include_directories(GunRoute PRIVATE ${CURL_INCLUDE_DIRS})
else()
  find_package(CURL REQUIRED)
  find_package(OpenGL REQUIRED)
  find_package(Threads REQUIRED)
  target_link_libraries(GunRoute PRIVATE ${SDL2_LIBRARIES} ${SDL2_LIBRARY} ${CURL_LIBRARIES} OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS})
  target_include_directories(GunRoute PRIVATE ${CURL_INCLUDE_DIRS})
endif()

if(NOT WIN32)
  target_compile_options(GunRoute PRIVATE -O2)
endif()

# Copiar fontes e dados para junto do executavel
add_custom_command(TARGET GunRoute POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:GunRoute>/fonts
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-Regular.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-SemiBold.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-Bold.ttf
    $<TARGET_FILE_DIR:GunRoute>/fonts
)
