function(find_cargo_target_directory CACHEVAR)
    if (DEFINED ${CACHEVAR})
        message(STATUS "Cached target path: ${${CACHEVAR}}")
        return()
    endif()

    if (DEFINED ENV{CARGO_TARGET_DIR})
        message(STATUS "Found CARGO_TARGET_DIR: $ENV{CARGO_TARGET_DIR}")
        set(${CACHEVAR} "$ENV{CARGO_TARGET_DIR}" CACHE PATH "Path to cargo target directory" FORCE)
        return()
    endif()

    set(CUR_DIR ${CMAKE_SOURCE_DIR})
    while (TRUE)
        get_filename_component(NEW_DIR ${CUR_DIR} DIRECTORY)
        set(TARGET_PATH "${NEW_DIR}/target")
        if (EXISTS "${TARGET_PATH}" AND IS_DIRECTORY "${TARGET_PATH}")
            message(STATUS "Found cargo target directory: ${TARGET_PATH}")
            set(${CACHEVAR} "${TARGET_PATH}" CACHE PATH "Path to cargo target directory" FORCE)
            return()
        endif()
        if ("${NEW_DIR}" STREQUAL "${CUR_DIR}")
            break()
        endif()
        set(CUR_DIR "${NEW_DIR}")
    endwhile()

    set(${CACHEVAR} "${CMAKE_SOURCE_DIR}/target" CACHE PATH "Path to cargo target directory" FORCE)
    message(STATUS "Using default cargo target directory: ${${CACHEVAR}}")
endfunction()


function(build_library_with_cargo_and_flapigen)
    set(options)
    set(oneValueArgs RUST_BUILD_CWD LIB_NAME HEADERS_OUT_DIR)
    set(multiValueArgs FLAPIGEN_SRCS)
    cmake_parse_arguments(args "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(RUST_BUILD_CWD "${args_RUST_BUILD_CWD}")
    set(LIB_NAME "${args_LIB_NAME}")
    set(HEADERS_OUT_DIR "${args_HEADERS_OUT_DIR}")
    set(FLAPIGEN_SRCS ${args_FLAPIGEN_SRCS})

    file(MAKE_DIRECTORY "${HEADERS_OUT_DIR}/cpp")

    get_filename_component(RUST_CRATE_NAME ${RUST_BUILD_CWD} NAME)

    find_program(CARGO_CMD cargo REQUIRED)

    # --- Generate C++ headers via cargo check (flapigen build.rs) ---
    message(STATUS "Generating C++ headers for Rust code (flapigen)")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env
            FLAPIGEN_CPP_INCLUDE_DIR=${HEADERS_OUT_DIR}
            ${CARGO_CMD} check --release
        WORKING_DIRECTORY ${RUST_BUILD_CWD}
        RESULT_VARIABLE retcode
    )
    if (NOT "${retcode}" STREQUAL "0")
        message(FATAL_ERROR "cargo check failed for ${RUST_CRATE_NAME}")
    endif()

    # --- Collect generated headers ---
    file(GLOB FLAPIGEN_CPP_HEADERS "${HEADERS_OUT_DIR}/cpp/*.h" "${HEADERS_OUT_DIR}/cpp/*.hpp")
    set(${LIB_NAME}_HEADERS ${FLAPIGEN_CPP_HEADERS} PARENT_SCOPE)

    # --- Track dependencies for reconfigure ---
    foreach(input_src ${FLAPIGEN_SRCS})
        get_filename_component(dep_path ${input_src} ABSOLUTE)
        if (NOT EXISTS "${dep_path}")
            message(FATAL_ERROR "${dep_path} does not exist")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dep_path}")
    endforeach()

    # --- Paths ---
    find_cargo_target_directory(TARGET_PATH)

    set(CARGO_BUILD_CMD ${CARGO_CMD} build --release)
    set(RUST_LIB_NAME "lib${RUST_CRATE_NAME}.a")
    set(RUST_LIB "${TARGET_PATH}/release/${RUST_LIB_NAME}")

    # --- Custom target for building ---
    add_custom_target(${LIB_NAME}_target
        COMMAND ${CMAKE_COMMAND} -E env
            FLAPIGEN_CPP_INCLUDE_DIR=${HEADERS_OUT_DIR}
            ${CARGO_BUILD_CMD}
        BYPRODUCTS "${RUST_LIB}"
        WORKING_DIRECTORY "${RUST_BUILD_CWD}"
    )

    # --- Imported library ---
    add_library(${LIB_NAME} STATIC IMPORTED GLOBAL)
    set_target_properties(${LIB_NAME} PROPERTIES
        IMPORTED_LOCATION "${RUST_LIB}"
        IMPORTED_NO_SONAME TRUE
        INTERFACE_INCLUDE_DIRECTORIES "${HEADERS_OUT_DIR}"
    )
    add_dependencies(${LIB_NAME} ${LIB_NAME}_target)

    # --- Platform-specific system libraries ---
    if (APPLE)
        target_link_libraries(${LIB_NAME} INTERFACE
            "-framework CoreFoundation"
            "-framework Security"
        )
    elseif (UNIX)
        target_link_libraries(${LIB_NAME} INTERFACE
            pthread
            dl
            m
        )
    # TODO: uncomment when I get around to Windows
    # elseif (WIN32)
    #     target_link_libraries(${LIB_NAME} INTERFACE
    #         ws2_32
    #         userenv
    #         bcrypt
    #         ntdll
    #     )
    endif()

    message(STATUS "Added imported Rust library: ${LIB_NAME} (${RUST_LIB})")
endfunction()
