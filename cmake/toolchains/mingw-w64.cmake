cmake_minimum_required(VERSION 3.21)

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(NW_MINGW_TRIPLET "x86_64-w64-mingw32" CACHE STRING "MinGW-w64 target triplet")
set(NW_MINGW_SYSROOT "" CACHE PATH "MinGW-w64 target sysroot; auto-detected if empty")

find_program(NW_MINGW_C_COMPILER NAMES "${NW_MINGW_TRIPLET}-gcc" REQUIRED)
find_program(NW_MINGW_CXX_COMPILER NAMES "${NW_MINGW_TRIPLET}-g++" REQUIRED)
find_program(NW_MINGW_RC_COMPILER NAMES "${NW_MINGW_TRIPLET}-windres")
find_program(NW_MINGW_DLLTOOL NAMES "${NW_MINGW_TRIPLET}-dlltool")
find_program(NW_MINGW_OBJDUMP NAMES "${NW_MINGW_TRIPLET}-objdump" REQUIRED)

set(CMAKE_C_COMPILER "${NW_MINGW_C_COMPILER}")
set(CMAKE_CXX_COMPILER "${NW_MINGW_CXX_COMPILER}")
if(NW_MINGW_RC_COMPILER)
  set(CMAKE_RC_COMPILER "${NW_MINGW_RC_COMPILER}")
endif()
set(CMAKE_OBJDUMP "${NW_MINGW_OBJDUMP}")

execute_process(
  COMMAND "${CMAKE_CXX_COMPILER}" -dumpmachine
  OUTPUT_VARIABLE _nw_triplet
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_VARIABLE _nw_triplet_error
  RESULT_VARIABLE _nw_triplet_result
)
if(NOT _nw_triplet_result EQUAL 0)
  message(FATAL_ERROR
    "MinGW-w64 compiler failed: ${CMAKE_CXX_COMPILER} -dumpmachine\n"
    "${_nw_triplet_error}")
endif()
if(NOT "${_nw_triplet}" STREQUAL "${NW_MINGW_TRIPLET}")
  message(FATAL_ERROR
    "Unexpected MinGW-w64 target '${_nw_triplet}', expected '${NW_MINGW_TRIPLET}'")
endif()

function(nw_is_valid_sysroot path result_var)
  set(_valid FALSE)
  if(path AND IS_DIRECTORY "${path}/include" AND IS_DIRECTORY "${path}/lib")
    set(_valid TRUE)
  endif()
  set(${result_var} "${_valid}" PARENT_SCOPE)
endfunction()

if(NW_MINGW_SYSROOT)
  nw_is_valid_sysroot("${NW_MINGW_SYSROOT}" _nw_sysroot_valid)
  if(NOT _nw_sysroot_valid)
    message(FATAL_ERROR
      "NW_MINGW_SYSROOT is not a valid MinGW-w64 sysroot: ${NW_MINGW_SYSROOT}")
  endif()
else()
  execute_process(
    COMMAND "${CMAKE_CXX_COMPILER}" -print-sysroot
    OUTPUT_VARIABLE _nw_printed_sysroot
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(_nw_printed_sysroot)
    nw_is_valid_sysroot("${_nw_printed_sysroot}" _nw_sysroot_valid)
    if(_nw_sysroot_valid)
      set(NW_MINGW_SYSROOT "${_nw_printed_sysroot}" CACHE PATH
          "MinGW-w64 target sysroot; auto-detected if empty" FORCE)
    endif()
  endif()
endif()

if(NOT NW_MINGW_SYSROOT)
  # -print-sysroot is empty on some distributions. Derive a candidate from the
  # compiler's actual target library path and verify it before using it.
  execute_process(
    COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=crt2.o
    OUTPUT_VARIABLE _nw_crt_path
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(IS_ABSOLUTE "${_nw_crt_path}" AND EXISTS "${_nw_crt_path}")
    get_filename_component(_nw_candidate "${_nw_crt_path}" REALPATH)
    get_filename_component(_nw_candidate "${_nw_candidate}" DIRECTORY)
    foreach(_nw_step RANGE 0 6)
      nw_is_valid_sysroot("${_nw_candidate}" _nw_sysroot_valid)
      if(_nw_sysroot_valid)
        set(NW_MINGW_SYSROOT "${_nw_candidate}" CACHE PATH
            "MinGW-w64 target sysroot; auto-detected if empty" FORCE)
        break()
      endif()
      get_filename_component(_nw_parent "${_nw_candidate}" DIRECTORY)
      if(_nw_parent STREQUAL _nw_candidate)
        break()
      endif()
      set(_nw_candidate "${_nw_parent}")
    endforeach()
  endif()
endif()

if(NOT NW_MINGW_SYSROOT)
  message(FATAL_ERROR
    "MinGW-w64 sysroot could not be determined for ${CMAKE_CXX_COMPILER}. "
    "Set NW_MINGW_SYSROOT to the actual target sysroot (a directory containing "
    "include/ and lib/).")
endif()

nw_is_valid_sysroot("${NW_MINGW_SYSROOT}" _nw_sysroot_valid)
if(NOT _nw_sysroot_valid)
  message(FATAL_ERROR
    "Invalid MinGW-w64 sysroot (missing include/ or lib/): ${NW_MINGW_SYSROOT}")
endif()

message(STATUS "MinGW-w64 target: ${_nw_triplet}")
message(STATUS "MinGW-w64 sysroot: ${NW_MINGW_SYSROOT}")

set(CMAKE_FIND_ROOT_PATH "${NW_MINGW_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
