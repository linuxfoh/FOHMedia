# Cross-platform build & packaging driver for companion-module-fohmedia.
# Invoked via:
#   cmake -DCOMPANION_SOURCE_DIR=<dir> -DOUTPUT_TGZ=<file> -DEXPECTED_TGZ_NAME=<name.tgz> -P scripts/build_companion_module.cmake
#
# Works across Linux, macOS (including GUI IDEs like CLion/Xcode where launchd
# PATH omits Homebrew/NVM/fnm/Volta), and Windows (MSVC/Ninja, npm.cmd).

cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED COMPANION_SOURCE_DIR OR "${COMPANION_SOURCE_DIR}" STREQUAL "")
    message(FATAL_ERROR "COMPANION_SOURCE_DIR must be provided.")
endif()
if(NOT DEFINED OUTPUT_TGZ OR "${OUTPUT_TGZ}" STREQUAL "")
    message(FATAL_ERROR "OUTPUT_TGZ must be provided.")
endif()
if(NOT DEFINED EXPECTED_TGZ_NAME OR "${EXPECTED_TGZ_NAME}" STREQUAL "")
    get_filename_component(EXPECTED_TGZ_NAME "${OUTPUT_TGZ}" NAME)
endif()

if(NOT EXISTS "${COMPANION_SOURCE_DIR}/package.json")
    message(FATAL_ERROR "Companion module package.json not found at '${COMPANION_SOURCE_DIR}/package.json'.")
endif()

# ---------------------------------------------------------------------------
# 1. Discover Node.js (>= 22 preferred) and matching npm across all 3 OSes
# ---------------------------------------------------------------------------
set(COMPANION_NODE_DIRS "")

if(DEFINED NODE_HINT_DIR AND EXISTS "${NODE_HINT_DIR}")
    list(APPEND COMPANION_NODE_DIRS "${NODE_HINT_DIR}")
endif()

if(NOT "$ENV{NVM_BIN}" STREQUAL "" AND EXISTS "$ENV{NVM_BIN}")
    list(APPEND COMPANION_NODE_DIRS "$ENV{NVM_BIN}")
endif()
if(NOT "$ENV{NVM_SYMLINK}" STREQUAL "" AND EXISTS "$ENV{NVM_SYMLINK}")
    list(APPEND COMPANION_NODE_DIRS "$ENV{NVM_SYMLINK}")
endif()

if(CMAKE_HOST_WIN32)
    if(NOT "$ENV{APPDATA}" STREQUAL "")
        file(GLOB _WIN_NVM_DIRS "$ENV{APPDATA}/nvm/v*")
        if(_WIN_NVM_DIRS)
            list(SORT _WIN_NVM_DIRS COMPARE NATURAL ORDER DESCENDING)
            list(APPEND COMPANION_NODE_DIRS ${_WIN_NVM_DIRS})
        endif()
        file(GLOB _WIN_FNM_APPDATA_DIRS "$ENV{APPDATA}/fnm/node-versions/v*/installation")
        if(_WIN_FNM_APPDATA_DIRS)
            list(SORT _WIN_FNM_APPDATA_DIRS COMPARE NATURAL ORDER DESCENDING)
            list(APPEND COMPANION_NODE_DIRS ${_WIN_FNM_APPDATA_DIRS})
        endif()
    endif()
    if(NOT "$ENV{LOCALAPPDATA}" STREQUAL "")
        file(GLOB _WIN_FNM_LOCAL_DIRS "$ENV{LOCALAPPDATA}/fnm/node-versions/v*/installation")
        if(_WIN_FNM_LOCAL_DIRS)
            list(SORT _WIN_FNM_LOCAL_DIRS COMPARE NATURAL ORDER DESCENDING)
            list(APPEND COMPANION_NODE_DIRS ${_WIN_FNM_LOCAL_DIRS})
        endif()
        list(APPEND COMPANION_NODE_DIRS "$ENV{LOCALAPPDATA}/Programs/nodejs")
    endif()
    if(NOT "$ENV{USERPROFILE}" STREQUAL "")
        list(APPEND COMPANION_NODE_DIRS "$ENV{USERPROFILE}/.volta/bin")
    endif()
    if(NOT "$ENV{ProgramFiles}" STREQUAL "")
        list(APPEND COMPANION_NODE_DIRS "$ENV{ProgramFiles}/nodejs")
    endif()
    list(APPEND COMPANION_NODE_DIRS "C:/Program Files/nodejs")
else()
    if(NOT "$ENV{HOME}" STREQUAL "")
        file(GLOB _NVM_VERSIONS "$ENV{HOME}/.nvm/versions/node/v*/bin")
        if(_NVM_VERSIONS)
            list(SORT _NVM_VERSIONS COMPARE NATURAL ORDER DESCENDING)
            list(APPEND COMPANION_NODE_DIRS ${_NVM_VERSIONS})
        endif()
        file(GLOB _FNM_LINUX_VERSIONS "$ENV{HOME}/.local/share/fnm/node-versions/v*/installation/bin")
        if(_FNM_LINUX_VERSIONS)
            list(SORT _FNM_LINUX_VERSIONS COMPARE NATURAL ORDER DESCENDING)
            list(APPEND COMPANION_NODE_DIRS ${_FNM_LINUX_VERSIONS})
        endif()
        file(GLOB _FNM_MAC_VERSIONS "$ENV{HOME}/Library/Application Support/fnm/node-versions/v*/installation/bin")
        if(_FNM_MAC_VERSIONS)
            list(SORT _FNM_MAC_VERSIONS COMPARE NATURAL ORDER DESCENDING)
            list(APPEND COMPANION_NODE_DIRS ${_FNM_MAC_VERSIONS})
        endif()
        list(APPEND COMPANION_NODE_DIRS
            "$ENV{HOME}/.volta/bin"
            "$ENV{HOME}/.local/share/mise/shims"
            "$ENV{HOME}/.asdf/shims"
        )
    endif()
    list(APPEND COMPANION_NODE_DIRS
        "/opt/homebrew/opt/node@24/bin"
        "/opt/homebrew/opt/node@22/bin"
        "/opt/homebrew/opt/node/bin"
        "/opt/homebrew/bin"
        "/usr/local/opt/node@24/bin"
        "/usr/local/opt/node@22/bin"
        "/usr/local/opt/node/bin"
        "/usr/local/bin"
        "/snap/bin"
        "/usr/bin"
    )
endif()

list(REMOVE_DUPLICATES COMPANION_NODE_DIRS)

function(get_node_major_version NODE_BIN OUT_MAJOR OUT_VER_STR)
    set(${OUT_MAJOR} 0 PARENT_SCOPE)
    set(${OUT_VER_STR} "" PARENT_SCOPE)
    execute_process(
        COMMAND "${NODE_BIN}" --version
        OUTPUT_VARIABLE _VER_OUT
        ERROR_QUIET
        RESULT_VARIABLE _VER_RES
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(_VER_RES EQUAL 0 AND _VER_OUT MATCHES "^v?([0-9]+)")
        set(${OUT_MAJOR} "${CMAKE_MATCH_1}" PARENT_SCOPE)
        set(${OUT_VER_STR} "${_VER_OUT}" PARENT_SCOPE)
    endif()
endfunction()

set(NODE_EXE "")
set(NODE_VERSION_STR "")
set(_FALLBACK_NODE_EXE "")
set(_FALLBACK_NODE_VER "")

unset(_PATH_NODE)
unset(_PATH_NODE CACHE)
find_program(_PATH_NODE NAMES node)
if(_PATH_NODE)
    get_node_major_version("${_PATH_NODE}" _PATH_MAJOR _PATH_VER)
    if(_PATH_MAJOR GREATER_EQUAL 22)
        set(NODE_EXE "${_PATH_NODE}")
        set(NODE_VERSION_STR "${_PATH_VER}")
    elseif(_PATH_MAJOR GREATER 0)
        set(_FALLBACK_NODE_EXE "${_PATH_NODE}")
        set(_FALLBACK_NODE_VER "${_PATH_VER}")
    endif()
endif()

if("${NODE_EXE}" STREQUAL "")
    foreach(_CAND_DIR IN LISTS COMPANION_NODE_DIRS)
        if(EXISTS "${_CAND_DIR}")
            unset(_CAND_NODE)
            unset(_CAND_NODE CACHE)
            find_program(_CAND_NODE NAMES node PATHS "${_CAND_DIR}" NO_DEFAULT_PATH)
            if(_CAND_NODE)
                get_node_major_version("${_CAND_NODE}" _CAND_MAJOR _CAND_VER)
                if(_CAND_MAJOR GREATER_EQUAL 22)
                    set(NODE_EXE "${_CAND_NODE}")
                    set(NODE_VERSION_STR "${_CAND_VER}")
                    break()
                elseif(_CAND_MAJOR GREATER 0 AND "${_FALLBACK_NODE_EXE}" STREQUAL "")
                    set(_FALLBACK_NODE_EXE "${_CAND_NODE}")
                    set(_FALLBACK_NODE_VER "${_CAND_VER}")
                endif()
            endif()
        endif()
    endforeach()
endif()

if("${NODE_EXE}" STREQUAL "" AND NOT "${_FALLBACK_NODE_EXE}" STREQUAL "")
    message(WARNING "Node.js >= 22 is recommended for Companion module packaging, found ${_FALLBACK_NODE_VER} at '${_FALLBACK_NODE_EXE}'. Attempting build...")
    set(NODE_EXE "${_FALLBACK_NODE_EXE}")
    set(NODE_VERSION_STR "${_FALLBACK_NODE_VER}")
endif()

if("${NODE_EXE}" STREQUAL "")
    message(FATAL_ERROR
        "Node.js (>= 22.0.0) is required to build and package the Bitfocus Companion module (${EXPECTED_TGZ_NAME}), "
        "but 'node' was not found in PATH or standard installation locations.\n"
        "Install Node.js 22+:\n"
        "  - macOS:   brew install node\n"
        "  - Windows: winget install OpenJS.NodeJS.LTS\n"
        "  - Linux:   install Node.js 22+ via nvm, fnm, or NodeSource"
    )
endif()

get_filename_component(NODE_BIN_DIR "${NODE_EXE}" DIRECTORY)

if(CMAKE_HOST_WIN32)
    set(_NPM_NAMES npm.cmd npm)
else()
    set(_NPM_NAMES npm)
endif()

unset(NPM_EXE)
unset(NPM_EXE CACHE)
find_program(NPM_EXE NAMES ${_NPM_NAMES} PATHS "${NODE_BIN_DIR}" NO_DEFAULT_PATH)
if(NOT NPM_EXE)
    unset(NPM_EXE)
    unset(NPM_EXE CACHE)
    find_program(NPM_EXE NAMES ${_NPM_NAMES} HINTS ${COMPANION_NODE_DIRS})
endif()

if(NOT NPM_EXE)
    message(FATAL_ERROR "'npm' was not found alongside Node.js ('${NODE_EXE}'). Ensure npm is installed.")
endif()

# Ensure child scripts with '#!/usr/bin/env node' resolve the selected Node binary
if(CMAKE_HOST_WIN32)
    set(ENV{PATH} "${NODE_BIN_DIR};$ENV{PATH}")
else()
    set(_EXTRA_UNIX_PATHS "${NODE_BIN_DIR}")
    if(EXISTS "/opt/homebrew/bin")
        set(_EXTRA_UNIX_PATHS "${_EXTRA_UNIX_PATHS}:/opt/homebrew/bin")
    endif()
    if(EXISTS "/usr/local/bin")
        set(_EXTRA_UNIX_PATHS "${_EXTRA_UNIX_PATHS}:/usr/local/bin")
    endif()
    set(ENV{PATH} "${_EXTRA_UNIX_PATHS}:$ENV{PATH}")
endif()

message(STATUS "Companion module build using Node ${NODE_VERSION_STR} (${NODE_EXE}) and npm (${NPM_EXE})")

# ---------------------------------------------------------------------------
# 2. Install npm dependencies when node_modules is missing or lockfile changed
# ---------------------------------------------------------------------------
if(EXISTS "${COMPANION_SOURCE_DIR}/package-lock.json")
    file(SHA256 "${COMPANION_SOURCE_DIR}/package-lock.json" LOCKFILE_HASH)
else()
    file(SHA256 "${COMPANION_SOURCE_DIR}/package.json" LOCKFILE_HASH)
endif()

set(STAMP_FILE "${COMPANION_SOURCE_DIR}/node_modules/.package-lock.sha256")
set(NEED_NPM_INSTALL FALSE)

if(NOT EXISTS "${COMPANION_SOURCE_DIR}/node_modules/@companion-module/tools/package.json"
   OR NOT EXISTS "${COMPANION_SOURCE_DIR}/node_modules/@companion-module/base/package.json"
   OR NOT EXISTS "${COMPANION_SOURCE_DIR}/node_modules/typescript/package.json"
   OR NOT EXISTS "${COMPANION_SOURCE_DIR}/node_modules/ws/package.json")
    set(NEED_NPM_INSTALL TRUE)
elseif(EXISTS "${STAMP_FILE}")
    file(READ "${STAMP_FILE}" EXISTING_STAMP_HASH)
    string(STRIP "${EXISTING_STAMP_HASH}" EXISTING_STAMP_HASH)
    if(NOT "${EXISTING_STAMP_HASH}" STREQUAL "${LOCKFILE_HASH}")
        set(NEED_NPM_INSTALL TRUE)
    endif()
else()
    # All required dependencies already exist locally; record current lockfile hash.
    file(WRITE "${STAMP_FILE}" "${LOCKFILE_HASH}\n")
endif()

if(NEED_NPM_INSTALL)
    message(STATUS "Installing npm dependencies in ${COMPANION_SOURCE_DIR}...")
    set(_NPM_INSTALL_RES 1)
    if(EXISTS "${COMPANION_SOURCE_DIR}/package-lock.json")
        execute_process(
            COMMAND "${NPM_EXE}" ci --no-audit --no-fund
            WORKING_DIRECTORY "${COMPANION_SOURCE_DIR}"
            RESULT_VARIABLE _NPM_INSTALL_RES
        )
    endif()
    if(NOT _NPM_INSTALL_RES EQUAL 0)
        execute_process(
            COMMAND "${NPM_EXE}" install --no-audit --no-fund
            WORKING_DIRECTORY "${COMPANION_SOURCE_DIR}"
            RESULT_VARIABLE _NPM_INSTALL_RES
        )
    endif()
    if(NOT _NPM_INSTALL_RES EQUAL 0)
        message(FATAL_ERROR "Failed to install Companion module npm dependencies (exit code ${_NPM_INSTALL_RES}).")
    endif()
    file(WRITE "${STAMP_FILE}" "${LOCKFILE_HASH}\n")
endif()

# ---------------------------------------------------------------------------
# 3. Compile TypeScript & package Companion .tgz archive
# ---------------------------------------------------------------------------
execute_process(
    COMMAND "${NPM_EXE}" run package
    WORKING_DIRECTORY "${COMPANION_SOURCE_DIR}"
    RESULT_VARIABLE _NPM_PKG_RES
)
if(NOT _NPM_PKG_RES EQUAL 0)
    message(FATAL_ERROR "Failed to build and package Companion module (exit code ${_NPM_PKG_RES}).")
endif()

set(GENERATED_TGZ "${COMPANION_SOURCE_DIR}/${EXPECTED_TGZ_NAME}")
if(NOT EXISTS "${GENERATED_TGZ}")
    message(FATAL_ERROR "Expected Companion module archive '${GENERATED_TGZ}' was not produced by 'npm run package'.")
endif()

file(SIZE "${GENERATED_TGZ}" _TGZ_SIZE)
if(_TGZ_SIZE LESS_EQUAL 0)
    message(FATAL_ERROR "Generated Companion module archive '${GENERATED_TGZ}' is empty.")
endif()

get_filename_component(OUTPUT_DIR "${OUTPUT_TGZ}" DIRECTORY)
file(MAKE_DIRECTORY "${OUTPUT_DIR}")

# Remove any older version .tgz archives in OUTPUT_DIR before copying current build
file(GLOB _OLD_OUTPUT_TGZS "${OUTPUT_DIR}/*.tgz")
foreach(_OLD_TGZ IN LISTS _OLD_OUTPUT_TGZS)
    if(NOT "${_OLD_TGZ}" STREQUAL "${OUTPUT_TGZ}")
        file(REMOVE "${_OLD_TGZ}")
    endif()
endforeach()

file(COPY "${GENERATED_TGZ}"
    DESTINATION "${OUTPUT_DIR}"
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
)

if(NOT EXISTS "${OUTPUT_TGZ}")
    message(FATAL_ERROR "Failed to stage Companion module archive to '${OUTPUT_TGZ}'.")
endif()

message(STATUS "Packaged Bitfocus Companion module: ${OUTPUT_TGZ} (${_TGZ_SIZE} bytes)")
