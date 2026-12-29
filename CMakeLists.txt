cmake_minimum_required(VERSION 3.25)
project(Vaelith VERSION 0.1.0 LANGUAGES C CXX)
if(UNIX AND NOT APPLE)
    # Packaged binaries live in bin/ and load bundled libraries from ../lib.
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
endif()
option(VAELITH_SANITIZE "Instrument Vaelith code with ASan and UBSan" OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(cmake/Dependencies.cmake)
include(CTest)

function(vaelith_target target)
    target_compile_features(${target} PUBLIC cxx_std_23)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow=local)
        if(VAELITH_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target} PUBLIC -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

file(GLOB_RECURSE engine_sources CONFIGURE_DEPENDS engine/*.cpp)
add_library(vaelith STATIC ${engine_sources})
vaelith_target(vaelith)
target_include_directories(vaelith PUBLIC "${PROJECT_SOURCE_DIR}")
target_include_directories(vaelith SYSTEM PUBLIC "${deps}/stb" "${deps}/bullet/src"
    "${deps}/json/single_include" "${deps}/enet/include")
target_compile_definitions(vaelith PUBLIC GLFW_INCLUDE_NONE PRIVATE VAELITH_ROOT="${PROJECT_SOURCE_DIR}")
target_include_directories(vaelith PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_compile_definitions(vaelith PRIVATE VAELITH_CXX="${CMAKE_CXX_COMPILER}"
    VAELITH_GLM="$<TARGET_PROPERTY:glm::glm,INTERFACE_INCLUDE_DIRECTORIES>")
target_link_libraries(vaelith PUBLIC ${CMAKE_DL_LIBS} glad glfw glm::glm Threads::Threads assimp
    BulletDynamics BulletCollision LinearMath OpenAL::OpenAL PkgConfig::SNDFILE enet)

function(vaelith_app name)
    add_executable(${name} ${ARGN})
    vaelith_target(${name})
    target_link_libraries(${name} PRIVATE vaelith)
endfunction()

file(GLOB_RECURSE editor_sources CONFIGURE_DEPENDS editor/*.cpp)
if(editor_sources)
    vaelith_app(vaelith_editor ${editor_sources})
    target_link_libraries(vaelith_editor PRIVATE imgui)
endif()
if(EXISTS "${PROJECT_SOURCE_DIR}/runtime/main.cpp")
    vaelith_app(vaelith_runtime runtime/main.cpp)
endif()

vaelith_app(vaelith_network examples/Multiplayer/main.cpp)

if(BUILD_TESTING)
    set(VAELITH_TEST_ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}")
    if(VAELITH_SANITIZE)
        list(APPEND VAELITH_TEST_ENVIRONMENT
            "LSAN_OPTIONS=suppressions=${PROJECT_SOURCE_DIR}/cmake/lsan.supp")
    endif()
    if(EXISTS "${PROJECT_SOURCE_DIR}/tests/completion.cpp")
        vaelith_app(completion_tests tests/completion.cpp editor/code/Format.cpp)
        add_test(NAME completion COMMAND completion_tests)
        set_tests_properties(completion PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 60)
    endif()
    foreach(name core console gameplay graphics network window terrain)
        if(EXISTS "${PROJECT_SOURCE_DIR}/tests/${name}.cpp")
            vaelith_app(${name}_tests tests/${name}.cpp)
            add_test(NAME ${name} COMMAND ${name}_tests)
            set_tests_properties(${name} PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 90)
        endif()
    endforeach()
    if(TARGET vaelith_editor)
        add_test(NAME editor_smoke COMMAND vaelith_editor --hidden --smoke --frames 18)
        set_tests_properties(editor_smoke PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 90)
    endif()
    if(TARGET vaelith_runtime)
        add_test(NAME runtime_smoke COMMAND vaelith_runtime --hidden --smoke --frames 24 --project
            "${PROJECT_SOURCE_DIR}/examples/Showcase/Showcase.vaelith")
        set_tests_properties(runtime_smoke PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 90)
        add_test(NAME gameplay_runtime_smoke COMMAND vaelith_runtime --hidden --smoke --frames 24
            --physics-debug --profiler --project
            "${PROJECT_SOURCE_DIR}/examples/GameplayDemo/GameplayDemo.vaelith")
        set_tests_properties(gameplay_runtime_smoke PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 90)
        find_package(Python3 COMPONENTS Interpreter)
        if(Python3_FOUND)
            add_test(NAME export_smoke COMMAND "${Python3_EXECUTABLE}"
                "${PROJECT_SOURCE_DIR}/tools/export_smoke.py" "$<TARGET_FILE:vaelith_runtime>")
            set_tests_properties(export_smoke PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
                ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 150)
        endif()
    endif()
    if(TARGET vaelith_network)
        add_test(NAME network_smoke COMMAND vaelith_network --hidden --smoke --frames 90)
        set_tests_properties(network_smoke PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            ENVIRONMENT "${VAELITH_TEST_ENVIRONMENT}" TIMEOUT 90)
    endif()
endif()
