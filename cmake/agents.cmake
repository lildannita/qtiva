# Agents build output: {CMAKE_BINARY_DIR}/agents (intermediate build cache)
set(QTIVA_AGENTS_BUILD_DIR "${CMAKE_BINARY_DIR}/agents"
    CACHE PATH "Output directory for agent builds")

# Packs output: {CMAKE_BINARY_DIR}/packs
set(QTIVA_PACKS_DIR "${CMAKE_BINARY_DIR}/packs"
    CACHE PATH "Output directory for assembled packs")

# Core version for pack manifests
if(DEFINED QTIVA_VERSION_MAJOR AND DEFINED QTIVA_VERSION_MINOR AND DEFINED QTIVA_VERSION_PATCH)
    set(QTIVA_CORE_VERSION "${QTIVA_VERSION_MAJOR}.${QTIVA_VERSION_MINOR}.${QTIVA_VERSION_PATCH}")
else()
    set(QTIVA_CORE_VERSION "0.0.0")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(_AGENT_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/agent")

# Generate C++ header with the path to the packs directory
configure_file(
    "${_AGENT_SRC_DIR}/packs_config.hpp.in"
    "${PROJECT_BINARY_DIR}/generated/packs_config.hpp"
    @ONLY
)

# Stamp file: rebuild only when sources change
set(_AGENTS_STAMP "${QTIVA_AGENTS_BUILD_DIR}/.build_stamp")
file(GLOB_RECURSE _AGENT_SOURCES
    CONFIGURE_DEPENDS
    "${_AGENT_SRC_DIR}/*.cpp"
    "${_AGENT_SRC_DIR}/*.hpp"
    "${_AGENT_SRC_DIR}/CMakeLists.txt"
)
file(GLOB_RECURSE _BUILD_SCRIPTS
    CONFIGURE_DEPENDS
    "${QTIVA_TOOLS_DIR}/build-agents.py"
    "${QTIVA_TOOLS_DIR}/buildlib/*.py"
)

# Agent build type: inherit from the main build, default to RelWithDebInfo
if(CMAKE_BUILD_TYPE)
    set(_AGENT_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
else()
    set(_AGENT_BUILD_TYPE "RelWithDebInfo")
endif()
message(STATUS "Agent build type: ${_AGENT_BUILD_TYPE}")

# Custom command: invoke the Python build script
add_custom_command(
    OUTPUT "${_AGENTS_STAMP}"
    COMMAND ${Python3_EXECUTABLE}
        "${QTIVA_TOOLS_DIR}/build-agents.py"
        --output-dir "${QTIVA_AGENTS_BUILD_DIR}"
        --source-dir "${_AGENT_SRC_DIR}"
        --build-type "${_AGENT_BUILD_TYPE}"
        --packs-dir "${QTIVA_PACKS_DIR}"
        --core-version "${QTIVA_CORE_VERSION}"
        ${QTIVA_MULTIBUILD_ARGS}
    COMMAND ${CMAKE_COMMAND} -E touch "${_AGENTS_STAMP}"
    DEPENDS ${_AGENT_SOURCES} ${_BUILD_SCRIPTS} "${QTIVA_QT_INSTALLS_FILE}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building agent libraries and assembling packs..."
    USES_TERMINAL
)
add_custom_target(build_agents ALL DEPENDS "${_AGENTS_STAMP}")

message(STATUS "Agents + packs enabled. Packs: ${QTIVA_PACKS_DIR}")
