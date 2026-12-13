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

set(TEST_SOURCES TestMain.cpp ../src/Config.cpp)
add_executable(${TEST_TARGET} ${TEST_SOURCES})
set_target_properties(${TEST_TARGET} PROPERTIES OUTPUT_NAME project-tests)
target_link_libraries(${TEST_TARGET} PRIVATE ${PROJECT_OPTIONS_TARGET} ${GLAD_OPENGL_TARGET})
# Catch2's headers are third-party code; keep the project's strict warning
# policy on our test source without treating vendor headers as project code.
target_link_libraries(${TEST_TARGET} PRIVATE Catch2::Catch2WithMain)
target_include_directories(${TEST_TARGET} SYSTEM PRIVATE ${Catch2_SOURCE_DIR}/src)
target_include_directories(${TEST_TARGET} PRIVATE ${PROJECT_INCLUDE_DIR})
target_compile_definitions(${TEST_TARGET} PRIVATE GBA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
if(MSVC)
  add_test(NAME ${TEST_TARGET} COMMAND ${TEST_TARGET})
else()
  include(Catch)
  catch_discover_tests(${TEST_TARGET})
endif()
