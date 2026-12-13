cmake_minimum_required(VERSION 3.24)

set(GBA_EMULATOR_VERSION "1.0.0" CACHE STRING "Game Boy Advance Emulator version")
if(NOT GBA_EMULATOR_VERSION MATCHES "^[0-9]+[.][0-9]+([.][0-9]+)?([.][0-9]+)?$")
  message(FATAL_ERROR "GBA_EMULATOR_VERSION must be numeric, such as 1.2.3")
endif()

project(gameboy_advance_emulator VERSION "${GBA_EMULATOR_VERSION}" LANGUAGES C CXX)

set(PROJECT_OPTIONS_TARGET ProjectOptions)
set(APP_TARGET GameBoyAdvanceEmulator)
set(UI_DEMO_TARGET UIDemo)
set(RENDERER_DEMO_TARGET Renderer2DDemo)
set(TEST_TARGET ProjectTests)
set(PROJECT_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(APP_LOCALE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/locales")
set(UI_DEMO_LOCALE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/examples/locales")

file(MAKE_DIRECTORY "${GENERATED_INCLUDE_DIR}")
configure_file(src/BuildInfo.hpp.in "${GENERATED_INCLUDE_DIR}/BuildInfo.hpp" @ONLY)

set(APP_ICON_RESOURCE_SOURCE)
set(APP_ICON_PPM_PATH)
set(LINUX_APP_ICON_PNG_PATH)
set(APP_ICON_ICO_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon.ico")
if(WIN32 AND EXISTS "${APP_ICON_ICO_PATH}")
  enable_language(RC)
  set(APP_ICON_RESOURCE_SOURCE "${GENERATED_INCLUDE_DIR}/ApplicationIcon.rc")
  configure_file(src/ApplicationIcon.rc.in "${APP_ICON_RESOURCE_SOURCE}" @ONLY)
elseif(NOT WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon.ppm")
  set(APP_ICON_PPM_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon.ppm")
endif()
if(UNIX AND NOT APPLE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon.png")
  set(LINUX_APP_ICON_PNG_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/app_icon.png")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

option(GBA_EMULATOR_DEVELOPMENT "Enable development diagnostics" ON)
option(GBA_EMULATOR_SANITIZERS "Enable runtime sanitizers (development builds only)" ${GBA_EMULATOR_DEVELOPMENT})
option(GBA_EMULATOR_BUILD_EXAMPLES "Build the UI and renderer demo applications" ON)

if(WIN32 AND GBA_EMULATOR_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  execute_process(
    COMMAND "${CMAKE_CXX_COMPILER}" -print-resource-dir
    RESULT_VARIABLE CLANG_RESOURCE_DIR_RESULT
    OUTPUT_VARIABLE CLANG_RESOURCE_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
  if(NOT CLANG_RESOURCE_DIR_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not locate the Clang runtime directory")
  endif()
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(CLANG_ASAN_RUNTIME_NAME clang_rt.asan_dynamic-x86_64.dll)
  else()
    set(CLANG_ASAN_RUNTIME_NAME clang_rt.asan_dynamic-i386.dll)
  endif()
  set(CLANG_ASAN_RUNTIME "${CLANG_RESOURCE_DIR}/lib/windows/${CLANG_ASAN_RUNTIME_NAME}")
  if(NOT EXISTS "${CLANG_ASAN_RUNTIME}")
    message(FATAL_ERROR "Could not find the Clang AddressSanitizer runtime: ${CLANG_ASAN_RUNTIME}")
  endif()
  file(MAKE_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
  configure_file("${CLANG_ASAN_RUNTIME}"
                 "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${CLANG_ASAN_RUNTIME_NAME}" COPYONLY)
endif()

add_library(${PROJECT_OPTIONS_TARGET} INTERFACE)
if(NOT GBA_EMULATOR_SANITIZERS)
  target_compile_definitions(${PROJECT_OPTIONS_TARGET} INTERFACE GBA_ARENA_REPLACE_GLOBAL_NEW=1)
endif()
if(MSVC)
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    /W4 /WX /permissive- /sdl /guard:cf
    $<$<CONFIG:Release>:/GS /O2 /GL>
    $<$<CONFIG:Debug>:/GS /Od /Zi>
  )
  target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE /DYNAMICBASE /NXCOMPAT /CETCOMPAT)
elseif(WIN32)
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
    -Werror -Wold-style-cast -Woverloaded-virtual -Wnull-dereference
    -fstack-protector-strong -fno-common -ftrivial-auto-var-init=zero
    $<$<CONFIG:Debug>:-O1 -g>
    $<$<CONFIG:Release>:-O3 -g -DNDEBUG>
  )
else()
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
    -Werror -Wold-style-cast -Woverloaded-virtual -Wnull-dereference
    -fstack-protector-strong -fstack-clash-protection -D_FORTIFY_SOURCE=3
    -fPIE -fno-common -ftrivial-auto-var-init=zero
    $<$<CONFIG:Debug>:-O1 -g3>
    $<$<CONFIG:Release>:-O3 -g -DNDEBUG>
  )
  target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE -pie -Wl,-z,relro,-z,now,-z,noexecstack)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE -fstack-protector-strong)
  endif()
endif()

if(GBA_EMULATOR_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  if(MSVC)
    message(FATAL_ERROR "GBA_EMULATOR_SANITIZERS currently requires GCC or Clang")
  endif()
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE -fsanitize=address,undefined)
endif()

find_package(OpenGL REQUIRED)
if(NOT WIN32)
  find_package(glfw3 3.4 QUIET)
endif()

include(FetchContent)
set(LIBMGBA_ONLY ON CACHE BOOL "Build mGBA as an embedded core only" FORCE)
set(M_CORE_GBA ON CACHE BOOL "Build the Game Boy Advance core" FORCE)
set(M_CORE_GB OFF CACHE BOOL "Disable the Game Boy core" FORCE)
set(DISABLE_DEPS ON CACHE BOOL "Build the embedded core without optional dependencies" FORCE)
set(BUILD_SHARED OFF CACHE BOOL "Build mGBA statically" FORCE)
set(BUILD_STATIC ON CACHE BOOL "Build a static mGBA library" FORCE)
set(MINIMAL_CORE 1 CACHE STRING "Build only the mGBA core features needed by the app" FORCE)
set(ENABLE_EXTRA ON CACHE BOOL "Build the required mGBA core submodules" FORCE)
set(BUILD_GL OFF CACHE BOOL "Disable mGBA OpenGL frontend support" FORCE)
set(BUILD_GLES2 OFF CACHE BOOL "Disable mGBA GLES frontend support" FORCE)
set(BUILD_GLES3 OFF CACHE BOOL "Disable mGBA GLES frontend support" FORCE)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()
FetchContent_Declare(
  mgba
  GIT_REPOSITORY https://github.com/mgba-emu/mgba.git
  GIT_TAG 0.10.5
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(mgba)
if(WIN32 AND CMAKE_C_COMPILER_ID MATCHES "Clang")
  foreach(MGBA_LINK_PROPERTY LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(MGBA_LINK_ITEMS mgba ${MGBA_LINK_PROPERTY})
    if(MGBA_LINK_ITEMS)
      list(REMOVE_ITEM MGBA_LINK_ITEMS m)
      set_property(TARGET mgba PROPERTY ${MGBA_LINK_PROPERTY} "${MGBA_LINK_ITEMS}")
    endif()
  endforeach()
endif()
target_include_directories(mgba SYSTEM INTERFACE
  "${mgba_SOURCE_DIR}/include"
  "${mgba_BINARY_DIR}/include"
)
FetchContent_Declare(
  glad
  GIT_REPOSITORY https://github.com/Dav1dde/glad.git
  GIT_TAG v2.0.8
  GIT_SHALLOW TRUE
)
if(NOT WIN32)
  if(NOT glfw3_FOUND)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "Disable GLFW documentation build" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "Disable GLFW test build" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "Disable GLFW example build" FORCE)
    FetchContent_Declare(
      glfw
      GIT_REPOSITORY https://github.com/glfw/glfw.git
      GIT_TAG 3.4
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(glfw)
  endif()
endif()
FetchContent_MakeAvailable(glad)

add_subdirectory("${glad_SOURCE_DIR}/cmake" "${glad_BINARY_DIR}")
set(GLAD_OPENGL_TARGET GladOpenGL46)
glad_add_library(${GLAD_OPENGL_TARGET} REPRODUCIBLE API gl:core=4.6)
get_target_property(GLAD_INCLUDE_DIRECTORIES ${GLAD_OPENGL_TARGET} INTERFACE_INCLUDE_DIRECTORIES)
if(GLAD_INCLUDE_DIRECTORIES)
  target_include_directories(${PROJECT_OPTIONS_TARGET} SYSTEM INTERFACE ${GLAD_INCLUDE_DIRECTORIES})
endif()

set(GRAPHICS_LIBRARIES OpenGL::GL ${GLAD_OPENGL_TARGET})
if(WIN32)
  list(APPEND GRAPHICS_LIBRARIES user32 gdi32 shell32)
else()
  list(APPEND GRAPHICS_LIBRARIES glfw)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 REQUIRED)
    list(APPEND GRAPHICS_LIBRARIES X11::X11)
  endif()
endif()
set(PROJECT_LIBRARIES ${PROJECT_OPTIONS_TARGET} ${GRAPHICS_LIBRARIES})
set(UI_COMPONENT_SOURCES
  src/Components/Card.cpp
  src/Components/Dropdown.cpp
  src/Components/PrimaryButton.cpp
  src/Components/SectionLabel.cpp
  src/Components/TitleBar.cpp
  src/Components/TonalButton.cpp
)
set(UI_LAYER_SOURCES
  src/UI/Renderer2D.cpp
  src/UI/UI.cpp
)
set(APP_SOURCES
  src/Main.cpp
  src/EmulatorApp.cpp
  src/EmulatorCore.cpp
  src/pages/LibraryPage.cpp
  src/pages/SettingsPage.cpp
  ${UI_COMPONENT_SOURCES}
  ${UI_LAYER_SOURCES}
  src/Window.cpp
  src/Config.cpp
  src/Localization.cpp
  src/Logger.cpp
  src/MemoryArena.cpp
)
set(UI_DEMO_SOURCES
  examples/UIDemo.cpp
  ${UI_COMPONENT_SOURCES}
  src/UI/Renderer2D.cpp
  src/UI/UI.cpp
  src/Config.cpp
  src/Localization.cpp
  src/Logger.cpp
  src/Window.cpp
  src/MemoryArena.cpp
)
set(RENDERER_DEMO_SOURCES
  examples/Renderer2DDemo.cpp
  src/UI/Renderer2D.cpp
  src/Logger.cpp
  src/MemoryArena.cpp
  src/Window.cpp
)

function(add_application_executable target entry_point)
  if(WIN32)
    add_executable(${target} WIN32 ${ARGN} ${APP_ICON_RESOURCE_SOURCE} src/PlatformEntry.cpp)
    if(APP_ICON_RESOURCE_SOURCE)
      target_compile_definitions(${target} PRIVATE GBA_APPLICATION_ICON_AVAILABLE=1)
    endif()
  else()
    add_executable(${target} ${ARGN} src/PlatformEntry.cpp)
  endif()
  target_compile_definitions(${target} PRIVATE GBA_APP_ENTRY_POINT=${entry_point})
  if(APP_ICON_PPM_PATH)
    target_compile_definitions(${target} PRIVATE GBA_APPLICATION_ICON_PATH="${APP_ICON_PPM_PATH}")
  endif()
endfunction()

add_application_executable(${APP_TARGET} RunEmulatorApp ${APP_SOURCES})
target_include_directories(${APP_TARGET} PRIVATE ${PROJECT_INCLUDE_DIR})
target_include_directories(${APP_TARGET} PRIVATE ${GENERATED_INCLUDE_DIR})
target_link_libraries(${APP_TARGET} PRIVATE ${PROJECT_LIBRARIES})
target_link_libraries(${APP_TARGET} PRIVATE mgba)
target_compile_definitions(${APP_TARGET} PRIVATE GBA_EMULATOR_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
target_compile_definitions(${APP_TARGET} PRIVATE GBA_EMULATOR_LOCALE_DIR="${APP_LOCALE_DIR}")
if(GBA_EMULATOR_DEVELOPMENT)
  target_compile_definitions(${APP_TARGET} PRIVATE GBA_EMULATOR_DEVELOPMENT=1)
endif()

if(GBA_EMULATOR_BUILD_EXAMPLES)
  add_application_executable(${UI_DEMO_TARGET} RunUIDemo ${UI_DEMO_SOURCES})
  set_target_properties(${UI_DEMO_TARGET} PROPERTIES OUTPUT_NAME UIDemo)
  add_application_executable(${RENDERER_DEMO_TARGET} RunRenderer2DDemo ${RENDERER_DEMO_SOURCES})
  set_target_properties(${RENDERER_DEMO_TARGET} PROPERTIES OUTPUT_NAME Renderer2DDemo)
  foreach(DEMO_TARGET ${RENDERER_DEMO_TARGET} ${UI_DEMO_TARGET})
    target_include_directories(${DEMO_TARGET} PRIVATE ${PROJECT_INCLUDE_DIR})
    target_link_libraries(${DEMO_TARGET} PRIVATE ${PROJECT_LIBRARIES})
    target_compile_definitions(${DEMO_TARGET} PRIVATE
      GBA_EMULATOR_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
  endforeach()
  target_compile_definitions(${UI_DEMO_TARGET} PRIVATE
    GBA_UI_DEMO_LOCALE_DIR="${UI_DEMO_LOCALE_DIR}"
  )
endif()

if(LINUX_APP_ICON_PNG_PATH)
  set(LINUX_APP_DESKTOP_FILE "${GENERATED_INCLUDE_DIR}/gba-emulator.desktop")
  configure_file(assets/gba-emulator.desktop.in "${LINUX_APP_DESKTOP_FILE}" @ONLY)
  install(TARGETS ${APP_TARGET} RUNTIME DESTINATION bin)
  install(FILES "${LINUX_APP_ICON_PNG_PATH}"
          DESTINATION share/icons/hicolor/64x64/apps RENAME gba-emulator.png)
  install(FILES "${LINUX_APP_DESKTOP_FILE}" DESTINATION share/applications)
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(test)
else()
  message(STATUS "BUILD_TESTING is disabled; skipping Catch2 and test targets")
endif()
