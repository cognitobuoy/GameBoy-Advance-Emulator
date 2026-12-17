include(FetchContent)

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.8.1
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Catch2)

# Instrument Catch2 like the project code so sanitizer runtimes see consistent allocations.
if(GBA_SANITIZERS_ACTIVE)
  target_compile_options(Catch2 PRIVATE ${GBA_SANITIZER_FLAGS})
  target_compile_options(Catch2WithMain PRIVATE ${GBA_SANITIZER_FLAGS})
endif()

# Clang diagnoses Catch2's __COUNTER__ macro as a C2y extension, and the project options make
# warnings errors. Older Clang releases and GCC lack this warning group, so probe for it.
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag(-Wc2y-extensions GBA_HAS_C2Y_EXTENSIONS_WARNING)
set(CATCH2_WARNING_EXCEPTIONS)
if(GBA_HAS_C2Y_EXTENSIONS_WARNING)
  set(CATCH2_WARNING_EXCEPTIONS -Wno-error=c2y-extensions)
endif()

set(TEST_SOURCES
  TestMain.cpp
  AudioRateControlTests.cpp
  EmulatorCoreTests.cpp
  EmulatorRomIntegrationTests.cpp
  RomLibraryTests.cpp
  UIStateTests.cpp
  GamepadTests.cpp
  MemoryArenaTests.cpp
  SingleInstanceTests.cpp
  ../src/AudioRateControl.cpp
  ../src/Config.cpp
  ../src/Gamepad.cpp
  ../src/KeyBindings.cpp
  ../src/KeyCode.cpp
  ../src/EmulatorCore.cpp
  ../src/Logger.cpp
  ../src/MemoryArena.cpp
  ../src/RomLibrary.cpp
  ../src/RomThumbnails.cpp
  ../src/SingleInstance.cpp
  ../src/UI/Animation.cpp
  ../src/UI/Focus.cpp
  ../src/UI/Renderer2D.cpp
  ../src/UI/TextEdit.cpp
  ../src/UI/Typography.cpp
  ../src/UI/AppIcon.cpp
  ../src/UI/UI.cpp
)

set(TEST_ROM_DIR "${CMAKE_CURRENT_BINARY_DIR}/roms")
file(MAKE_DIRECTORY "${TEST_ROM_DIR}")
foreach(TEST_ROM disabled-bg-semitrans-blend.gba keyirq.gba obj-2d-wrap.gba)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/roms/${TEST_ROM}"
                 "${TEST_ROM_DIR}/${TEST_ROM}" COPYONLY)
endforeach()

add_executable(${TEST_TARGET} ${TEST_SOURCES})
set_target_properties(${TEST_TARGET} PROPERTIES OUTPUT_NAME project-tests)
target_link_libraries(${TEST_TARGET} PRIVATE ${PROJECT_OPTIONS_TARGET} ${GLAD_OPENGL_TARGET}
                      Threads::Threads)
# Catch2's headers are third-party code; keep the project's strict warning
# policy on our test source without treating vendor headers as project code.
target_link_libraries(${TEST_TARGET} PRIVATE Catch2::Catch2WithMain)
target_include_directories(${TEST_TARGET} SYSTEM PRIVATE ${Catch2_SOURCE_DIR}/src)
target_include_directories(${TEST_TARGET} PRIVATE ${PROJECT_INCLUDE_DIR})
target_compile_definitions(${TEST_TARGET} PRIVATE GBA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(${TEST_TARGET} PRIVATE GBA_TEST_ROM_DIR="${TEST_ROM_DIR}")
target_compile_options(${TEST_TARGET} PRIVATE ${CATCH2_WARNING_EXCEPTIONS})
if(MSVC)
  add_test(NAME ${TEST_TARGET} COMMAND ${TEST_TARGET})
else()
  include(Catch)
  catch_discover_tests(${TEST_TARGET} DISCOVERY_MODE PRE_TEST)
endif()

# End-to-end UI tests open a real OpenGL 4.6 window and drive every widget with a simulated
# pointer. On machines without such a driver (headless CI) every case is skipped, and Catch2
# exits with code 4, which CTest reports as skipped rather than failed.
set(UI_E2E_TEST_SOURCES
  UIEndToEndTests.cpp
  ${UI_COMPONENT_SOURCES}
  ${UI_LAYER_SOURCES}
  src/Config.cpp
  src/Gamepad.cpp
  src/KeyBindings.cpp
  src/KeyCode.cpp
  src/Logger.cpp
  src/MemoryArena.cpp
  src/Window.cpp
)
list(TRANSFORM UI_E2E_TEST_SOURCES PREPEND "${PROJECT_SOURCE_DIR}/" REGEX "^src/")
add_executable(${UI_E2E_TEST_TARGET} ${UI_E2E_TEST_SOURCES})
set_target_properties(${UI_E2E_TEST_TARGET} PROPERTIES OUTPUT_NAME ui-e2e-tests)
target_link_libraries(${UI_E2E_TEST_TARGET} PRIVATE ${PROJECT_LIBRARIES} Catch2::Catch2WithMain)
target_include_directories(${UI_E2E_TEST_TARGET} SYSTEM PRIVATE ${Catch2_SOURCE_DIR}/src)
target_include_directories(${UI_E2E_TEST_TARGET} PRIVATE ${PROJECT_INCLUDE_DIR})
target_compile_options(${UI_E2E_TEST_TARGET} PRIVATE ${CATCH2_WARNING_EXCEPTIONS})
add_test(NAME ${UI_E2E_TEST_TARGET} COMMAND ${UI_E2E_TEST_TARGET})
set_tests_properties(${UI_E2E_TEST_TARGET} PROPERTIES SKIP_RETURN_CODE 4 LABELS ui-e2e)
