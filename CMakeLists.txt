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
set(UI_E2E_TEST_TARGET UIEndToEndTests)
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

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
# Defines the ProjectOptions interface target with per-compiler warning, hardening,
# optimization, sanitizer, and linker settings.
include(ProjectOptions)

find_package(OpenGL REQUIRED)
if(NOT WIN32)
  find_package(glfw3 3.4 QUIET)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(ALSA QUIET)
endif()

include(FetchContent)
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
  list(APPEND GRAPHICS_LIBRARIES user32 gdi32 shell32 dwmapi)
else()
  list(APPEND GRAPHICS_LIBRARIES glfw)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 REQUIRED)
    list(APPEND GRAPHICS_LIBRARIES X11::X11)
  endif()
endif()
# Library thumbnails are captured on worker threads.
find_package(Threads REQUIRED)
set(PROJECT_LIBRARIES ${PROJECT_OPTIONS_TARGET} ${GRAPHICS_LIBRARIES} Threads::Threads)
set(UI_COMPONENT_SOURCES
  src/Components/AppIconCache.cpp
  src/Components/Card.cpp
  src/Components/ChoiceDialog.cpp
  src/Components/ControllerDiagram.cpp
  src/Components/Dropdown.cpp
  src/Components/KeyCap.cpp
  src/Components/PrimaryButton.cpp
  src/Components/RadioGroup.cpp
  src/Components/SectionLabel.cpp
  src/Components/ThemePicker.cpp
  src/Components/TitleBar.cpp
  src/Components/TonalButton.cpp
)
set(UI_LAYER_SOURCES
  src/UI/Animation.cpp
  src/UI/AppIcon.cpp
  src/UI/Focus.cpp
  src/UI/Renderer2D.cpp
  src/UI/TextEdit.cpp
  src/UI/Typography.cpp
  src/UI/UI.cpp
)
# The emulator core runs every emulated instruction, so it is built once as a library that is
# optimized even in Debug builds (see GBA_OPTIMIZE_IN_DEBUG in cmake/ProjectOptions.cmake).
option(GBA_EMULATOR_OPTIMIZE_CORE "Optimize the emulator core in Debug builds" ON)
set(EMULATOR_CORE_TARGET GbaEmulatorCore)
add_library(${EMULATOR_CORE_TARGET} STATIC src/EmulatorCore.cpp)
target_include_directories(${EMULATOR_CORE_TARGET} PUBLIC ${PROJECT_INCLUDE_DIR})
target_link_libraries(${EMULATOR_CORE_TARGET} PRIVATE ${PROJECT_OPTIONS_TARGET})
set_target_properties(${EMULATOR_CORE_TARGET} PROPERTIES
                      GBA_OPTIMIZE_IN_DEBUG ${GBA_EMULATOR_OPTIMIZE_CORE})

set(APP_SOURCES
  src/Main.cpp
  src/AudioOutput.cpp
  src/AudioRateControl.cpp
  src/EmulatorApp.cpp
  src/GamepadInput.cpp
  src/pages/ControllerPage.cpp
  src/pages/LibraryPage.cpp
  src/pages/PageWidgets.cpp
  src/pages/SettingsPage.cpp
  src/RomLibrary.cpp
  src/RomThumbnails.cpp
  src/SingleInstance.cpp
  ${UI_COMPONENT_SOURCES}
  ${UI_LAYER_SOURCES}
  src/Window.cpp
  src/Config.cpp
  src/Gamepad.cpp
  src/KeyBindings.cpp
  src/KeyCode.cpp
  src/Localization.cpp
  src/Logger.cpp
  src/MemoryArena.cpp
)
set(UI_DEMO_SOURCES
  examples/UIDemo.cpp
  ${UI_COMPONENT_SOURCES}
  ${UI_LAYER_SOURCES}
  src/Config.cpp
  src/Gamepad.cpp
  src/KeyBindings.cpp
  src/KeyCode.cpp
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
target_link_libraries(${APP_TARGET} PRIVATE ${PROJECT_LIBRARIES} ${EMULATOR_CORE_TARGET})
if(WIN32)
  # winmm plays audio; hid reads PlayStation and other HID controllers.
  target_link_libraries(${APP_TARGET} PRIVATE winmm hid)
elseif(ALSA_FOUND)
  target_link_libraries(${APP_TARGET} PRIVATE ALSA::ALSA)
  target_compile_definitions(${APP_TARGET} PRIVATE GBA_AUDIO_ALSA=1)
endif()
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
  endforeach()
  # The renderer demo draws the bundled icon image to show image loading.
  target_compile_definitions(${RENDERER_DEMO_TARGET} PRIVATE
    GBA_EMULATOR_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
  )
  target_compile_definitions(${UI_DEMO_TARGET} PRIVATE
    GBA_UI_DEMO_LOCALE_DIR="${UI_DEMO_LOCALE_DIR}"
  )

  add_executable(EmulatorRomDemo
    examples/EmulatorRomDemo.cpp
    src/Logger.cpp
    src/MemoryArena.cpp
  )
  target_include_directories(EmulatorRomDemo PRIVATE ${PROJECT_INCLUDE_DIR})
  target_link_libraries(EmulatorRomDemo PRIVATE ${PROJECT_OPTIONS_TARGET} ${EMULATOR_CORE_TARGET})

  add_executable(EmulatorRomTester
    examples/EmulatorRomTester.cpp
    src/Logger.cpp
    src/MemoryArena.cpp
  )
  target_include_directories(EmulatorRomTester PRIVATE ${PROJECT_INCLUDE_DIR})
  target_link_libraries(EmulatorRomTester PRIVATE ${PROJECT_OPTIONS_TARGET} ${EMULATOR_CORE_TARGET})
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
