# Resolve agents output dir: builds/../agents => builds/agents
# (assumes CMAKE_BINARY_DIR is something like builds/desktop)
get_filename_component(_BUILDS_ROOT "${CMAKE_BINARY_DIR}" DIRECTORY)
set(QTIVA_AGENTS_BUILD_DIR "${_BUILDS_ROOT}/agents"
    CACHE PATH "Output directory for agent builds")
get_filename_component(QTIVA_AGENTS_BUILD_DIR
    "${QTIVA_AGENTS_BUILD_DIR}" ABSOLUTE)
unset(_BUILDS_ROOT)

set(QTIVA_AGENTS_LIB_DIR "${QTIVA_AGENTS_BUILD_DIR}/lib")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(_AGENT_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/agent")

# Generate C++ header with the path to built agent libraries
configure_file(
    "${_AGENT_SRC_DIR}/agents_config.hpp.in"
    "${PROJECT_BINARY_DIR}/generated/agents_config.hpp"
    @ONLY
)

# Stamp file: rebuild only when sources change
set(_AGENTS_STAMP "${QTIVA_AGENTS_BUILD_DIR}/.build_stamp")
file(GLOB_RECURSE _AGENT_SOURCES
    CONFIGURE_DEPENDS
    "${_AGENT_SRC_DIR}/*.cpp"
    "${_AGENT_SRC_DIR}/*.hpp"
    "${_AGENT_SRC_DIR}/build-agents.py"
    "${_AGENT_SRC_DIR}/CMakeLists.txt"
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
        "${_AGENT_SRC_DIR}/build-agents.py"
        --output-dir "${QTIVA_AGENTS_BUILD_DIR}"
        --source-dir "${_AGENT_SRC_DIR}"
        --build-type "${_AGENT_BUILD_TYPE}"
        ${MULTIBUILD_ARGS}
    COMMAND ${CMAKE_COMMAND} -E touch "${_AGENTS_STAMP}"
    DEPENDS ${_AGENT_SOURCES}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building agent libraries for all Qt versions..."
    USES_TERMINAL
)
add_custom_target(build_agents ALL DEPENDS "${_AGENTS_STAMP}")

message(STATUS "Agents enabled. Output: ${QTIVA_AGENTS_LIB_DIR}")
