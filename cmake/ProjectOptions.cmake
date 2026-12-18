# Compiler and linker settings shared by every project executable, applied through the
# ProjectOptions interface target. Flags are chosen by command-line style, not by platform:
#
#   MSVC-style  cl.exe and clang-cl (CMake sets MSVC for both)
#   GNU-style   GCC, Clang, and AppleClang, including clang++ targeting the MSVC ABI on Windows
#
# Build-type defaults such as -O3/-DNDEBUG and /O2 /Zi come from CMake itself and are not
# repeated here.

include_guard(GLOBAL)

include(CheckCXXCompilerFlag)
include(CheckIPOSupported)
include(CheckLinkerFlag)
include(CheckPIESupported)

add_library(${PROJECT_OPTIONS_TARGET} INTERFACE)

set(GBA_COMPILER_IS_CLANG_CL OFF)
if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  set(GBA_COMPILER_IS_CLANG_CL ON)
endif()
set(GBA_LINKER_IS_ELF OFF)
if(NOT WIN32 AND NOT APPLE)
  set(GBA_LINKER_IS_ELF ON)
endif()

# Optimized configurations: Release, RelWithDebInfo, and MinSizeRel.
set(GBA_OPTIMIZED_CONFIG "$<NOT:$<CONFIG:Debug>>")

# A target whose GBA_OPTIMIZE_IN_DEBUG property is true is optimized in Debug builds too. The
# emulator core sets it: an unoptimized core runs demanding games below full speed, which also
# starves the audio. Everything else keeps the unoptimized Debug build for debugging.
set(GBA_FAST_DEBUG_TARGET "$<AND:$<CONFIG:Debug>,$<BOOL:$<TARGET_PROPERTY:GBA_OPTIMIZE_IN_DEBUG>>>")
set(GBA_PLAIN_DEBUG_TARGET
    "$<AND:$<CONFIG:Debug>,$<NOT:$<BOOL:$<TARGET_PROPERTY:GBA_OPTIMIZE_IN_DEBUG>>>>")

# Adds each flag the C++ compiler accepts; unsupported hardening flags are skipped rather than
# breaking older toolchains.
function(gba_add_supported_compile_options)
  foreach(flag IN LISTS ARGN)
    string(MAKE_C_IDENTIFIER "GBA_HAS_CXX_FLAG${flag}" result)
    check_cxx_compiler_flag("${flag}" ${result})
    if(${result})
      target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE "${flag}")
    endif()
  endforeach()
endfunction()

function(gba_add_supported_link_options)
  foreach(flag IN LISTS ARGN)
    string(MAKE_C_IDENTIFIER "GBA_HAS_LINK_FLAG${flag}" result)
    check_linker_flag(CXX "${flag}" ${result})
    if(${result})
      target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE "${flag}")
    endif()
  endforeach()
endfunction()

# --- Sanitizers ---------------------------------------------------------------------------------
# AddressSanitizer and UndefinedBehaviorSanitizer are wired up for GNU-style compilers only.
# Elsewhere the request is reported and ignored, so the build keeps the arena's global
# allocation replacement instead of silently losing it.
set(GBA_SANITIZERS_ACTIVE OFF)
if(GBA_EMULATOR_SANITIZERS)
  if(MSVC)
    message(WARNING
      "GBA_EMULATOR_SANITIZERS needs GCC or Clang with GNU-style options; building "
      "${CMAKE_CXX_COMPILER_ID} without sanitizers.")
  else()
    set(GBA_SANITIZERS_ACTIVE ON)
  endif()
endif()
set(GBA_SANITIZER_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)

if(GBA_SANITIZERS_ACTIVE)
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE ${GBA_SANITIZER_FLAGS})
  target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE -fsanitize=address,undefined)
else()
  # AddressSanitizer supplies its own global allocation functions.
  target_compile_definitions(${PROJECT_OPTIONS_TARGET} INTERFACE GBA_ARENA_REPLACE_GLOBAL_NEW=1)
endif()

if(GBA_SANITIZERS_ACTIVE AND WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  # Clang on Windows links the dynamic ASan runtime; copy it beside the executables.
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

# --- Link-time optimization ---------------------------------------------------------------------
# CMake picks the matching compiler and linker flags (/GL with /LTCG, or -flto with the right
# archiver). Sanitized builds skip it: they are for debugging and link much faster without it.
# It is on by default only for cl.exe. Clang's ThinLTO build on Windows crashed every test at
# startup while the same build without LTO passed, and Clang/GCC LTO elsewhere is untested, so
# other toolchains opt in with -DGBA_EMULATOR_IPO=ON.
set(GBA_IPO_DEFAULT OFF)
if(MSVC AND NOT GBA_COMPILER_IS_CLANG_CL)
  set(GBA_IPO_DEFAULT ON)
endif()
option(GBA_EMULATOR_IPO "Use link-time optimization in optimized configurations"
       ${GBA_IPO_DEFAULT})
if(GBA_EMULATOR_IPO AND NOT GBA_SANITIZERS_ACTIVE)
  check_ipo_supported(RESULT GBA_IPO_SUPPORTED OUTPUT GBA_IPO_OUTPUT LANGUAGES C CXX)
  if(GBA_IPO_SUPPORTED)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO ON)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL ON)
  else()
    message(STATUS "Link-time optimization is not available: ${GBA_IPO_OUTPUT}")
  endif()
endif()

# --- Position-independent executables -----------------------------------------------------------
# CMake adds -fPIE and -pie where the toolchain supports them (no-op for Windows PE images).
check_pie_supported(OUTPUT_VARIABLE GBA_PIE_OUTPUT LANGUAGES C CXX)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
  # --- MSVC-style compilers: cl.exe and clang-cl ------------------------------------------------
  # CMake's Debug flags disable optimization and add runtime checks, which cannot be combined
  # with /O2. Move them from the global flags to each target, so one that is optimized in Debug
  # can leave them out.
  foreach(flag /Od /Ob0 /RTC1)
    string(REPLACE "${flag}" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
  endforeach()
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    "$<${GBA_PLAIN_DEBUG_TARGET}:/Od;/Ob0;/RTC1>"
    "$<${GBA_FAST_DEBUG_TARGET}:/O2;/Ob2>"
  )
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    /W4 /WX /permissive- /utf-8
    /GS          # Buffer security checks.
    /guard:cf    # Control Flow Guard metadata; the linker enables it with /GUARD:CF below.
    "$<${GBA_OPTIMIZED_CONFIG}:/Gy;/Gw>" # Function- and data-level linking for /OPT:REF,ICF.
  )
  if(GBA_COMPILER_IS_CLANG_CL)
    # clang-cl maps /W4 to -Wall -Wextra; add the stricter checks the GNU-style build uses.
    target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
      -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast
      -Woverloaded-virtual -Wnull-dereference
    )
  else()
    target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
      /sdl                 # Additional security checks.
      /Zc:__cplusplus      # Report the real language version in __cplusplus.
      /Zc:preprocessor     # Standard-conforming preprocessor.
      /Zc:inline           # Drop unreferenced inline functions and data.
      /Zc:throwingNew      # operator new throws, as the arena allocator does.
    )
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
      target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE /MP)
    endif()
  endif()

  # link.exe and lld-link options. Incremental linking is incompatible with Control Flow Guard,
  # so it is turned off; CMake's Debug default enables it otherwise.
  target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    /DYNAMICBASE /NXCOMPAT /GUARD:CF /INCREMENTAL:NO
    "$<${GBA_OPTIMIZED_CONFIG}:/OPT:REF;/OPT:ICF>"
  )
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE /HIGHENTROPYVA)
  endif()
  set(GBA_TARGET_ARCHITECTURE "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
  if(NOT GBA_TARGET_ARCHITECTURE)
    set(GBA_TARGET_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  if(GBA_TARGET_ARCHITECTURE MATCHES "^(x64|X86|AMD64|x86_64|x86|i[3-6]86)$")
    # Intel CET shadow-stack compatibility exists only for x86 and x64 images.
    target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE /CETCOMPAT)
  endif()
else()
  # --- GNU-style compilers: GCC, Clang, AppleClang ----------------------------------------------
  target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
    -Werror -Wold-style-cast -Woverloaded-virtual -Wnull-dereference
    # Debug builds keep light optimization so the emulator runs at full speed and
    # _FORTIFY_SOURCE, which needs an optimizing build, stays active.
    "$<$<CONFIG:Debug>:-O1>"
    "$<${GBA_FAST_DEBUG_TARGET}:-O2>"
    "$<${GBA_OPTIMIZED_CONFIG}:-ffunction-sections;-fdata-sections>"
  )
  if(NOT WIN32)
    target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE "$<$<CONFIG:Debug>:-g3>")
  endif()
  gba_add_supported_compile_options(
    -fstack-protector-strong
    -ftrivial-auto-var-init=zero
  )
  if(NOT WIN32)
    # Stack-clash probes and Intel CET; Windows uses /GS-style checks from the MSVC ABI instead.
    gba_add_supported_compile_options(-fstack-clash-protection -fcf-protection=full)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT GBA_SANITIZERS_ACTIVE)
    # Distribution compilers may predefine _FORTIFY_SOURCE; redefining it without -U warns,
    # and -Werror would make that fatal. Sanitizers do their own, stricter checking.
    target_compile_options(${PROJECT_OPTIONS_TARGET} INTERFACE
      -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3
    )
  endif()

  if(WIN32)
    # clang++ targeting the MSVC ABI links with lld-link: enable the same image hardening as
    # the MSVC-style build and strip unreferenced sections in optimized builds.
    gba_add_supported_link_options(LINKER:/DYNAMICBASE LINKER:/NXCOMPAT LINKER:/CETCOMPAT)
    target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE
      "$<${GBA_OPTIMIZED_CONFIG}:LINKER:/OPT:REF,/OPT:ICF>"
    )
  elseif(APPLE)
    target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE
      "$<${GBA_OPTIMIZED_CONFIG}:LINKER:-dead_strip>"
    )
  elseif(GBA_LINKER_IS_ELF)
    # Full RELRO, a non-executable stack, and only the shared libraries actually used.
    gba_add_supported_link_options(
      LINKER:-z,relro LINKER:-z,now LINKER:-z,noexecstack LINKER:--as-needed
    )
    target_link_options(${PROJECT_OPTIONS_TARGET} INTERFACE
      "$<${GBA_OPTIMIZED_CONFIG}:LINKER:--gc-sections;LINKER:-O1>"
    )
  endif()
endif()
