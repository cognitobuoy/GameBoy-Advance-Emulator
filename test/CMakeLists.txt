include(FetchContent)

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.8.1
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Catch2)

if(GBA_EMULATOR_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(Catch2 PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_compile_options(Catch2WithMain PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()

set(TEST_SOURCES
  TestMain.cpp
  EmulatorCoreTests.cpp
  EmulatorRomIntegrationTests.cpp
  RomLibraryTests.cpp
  UIStateTests.cpp
  ../src/Config.cpp
  ../src/KeyBindings.cpp
  ../src/KeyCode.cpp
  ../src/EmulatorCore.cpp
  ../src/Logger.cpp
  ../src/MemoryArena.cpp
  ../src/RomLibrary.cpp
  ../src/RomThumbnails.cpp
  ../src/UI/Animation.cpp
  ../src/UI/Renderer2D.cpp
  ../src/UI/TextEdit.cpp
  ../src/UI/Typography.cpp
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
# Catch2 uses __COUNTER__ to generate unique test names. Recent Clang versions
# warn about this extension in C++20 mode; keep that vendor macro warning from
# failing the project test target under -Werror.
target_include_directories(${TEST_TARGET} SYSTEM PRIVATE ${Catch2_SOURCE_DIR}/src)
target_include_directories(${TEST_TARGET} PRIVATE ${PROJECT_INCLUDE_DIR})
target_compile_definitions(${TEST_TARGET} PRIVATE GBA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(${TEST_TARGET} PRIVATE GBA_TEST_ROM_DIR="${TEST_ROM_DIR}")
# Clang diagnoses Catch2's __COUNTER__ macro as a C2y extension. The project
# options target adds -Werror, so make this exception a later option.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(${TEST_TARGET} PRIVATE -Wno-error=c2y-extensions)
endif()
if(MSVC)
  add_test(NAME ${TEST_TARGET} COMMAND ${TEST_TARGET})
else()
  include(Catch)
  catch_discover_tests(${TEST_TARGET} DISCOVERY_MODE PRE_TEST)
endif()
