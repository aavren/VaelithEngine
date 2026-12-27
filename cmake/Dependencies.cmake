find_package(glfw3 3.4 REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(OpenAL REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
set(deps "${PROJECT_SOURCE_DIR}/.deps")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/cmake/fetch.py"
                COMMAND_ERROR_IS_FATAL ANY)

add_library(glad STATIC third_party/glad/src/gl.c)
target_include_directories(glad PUBLIC third_party/glad/include)

set(BUILD_SHARED_LIBS OFF)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(BULLET_PHYSICS_SOURCE_DIR "${deps}/bullet")
set(BULLET_VERSION 3.25)
foreach(lib LinearMath BulletCollision BulletDynamics)
    add_subdirectory("${deps}/bullet/src/${lib}" "vendor/${lib}" EXCLUDE_FROM_ALL)
endforeach()
add_subdirectory("${deps}/enet" vendor/enet EXCLUDE_FROM_ALL)

foreach(option ASSIMP_BUILD_TESTS ASSIMP_INSTALL ASSIMP_WARNINGS_AS_ERRORS
               ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT
               ASSIMP_BUILD_ASSIMP_TOOLS ASSIMP_BUILD_SAMPLES ASSIMP_BUILD_ZLIB)
    set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
set(ASSIMP_BUILD_OBJ_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_NO_EXPORT ON CACHE BOOL "" FORCE)
add_subdirectory("${deps}/assimp" vendor/assimp EXCLUDE_FROM_ALL)
# Some distributions install unzip.h under minizip without advertising the subdirectory.
find_path(MINIZIP_HEADERS unzip.h PATH_SUFFIXES minizip)
if(MINIZIP_HEADERS)
    target_include_directories(assimp PRIVATE "${MINIZIP_HEADERS}")
endif()

file(GLOB lua_sources "${deps}/lua/src/*.c")
list(REMOVE_ITEM lua_sources "${deps}/lua/src/lua.c" "${deps}/lua/src/luac.c")
add_library(lua54 STATIC ${lua_sources})
target_include_directories(lua54 SYSTEM PUBLIC "${deps}/lua/src")
if(UNIX)
    target_compile_definitions(lua54 PRIVATE LUA_USE_POSIX)
endif()

set(gui "${deps}/imgui")
add_library(imgui STATIC
    "${gui}/imgui.cpp" "${gui}/imgui_draw.cpp" "${gui}/imgui_tables.cpp" "${gui}/imgui_widgets.cpp"
    "${gui}/backends/imgui_impl_glfw.cpp" "${gui}/backends/imgui_impl_opengl3.cpp"
    "${gui}/misc/cpp/imgui_stdlib.cpp" "${deps}/guizmo/src/ImGuizmo.cpp")
target_include_directories(imgui SYSTEM PUBLIC "${gui}" "${gui}/backends" "${gui}/misc/cpp" "${deps}/guizmo/src")
target_link_libraries(imgui PUBLIC glfw)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    foreach(lib LinearMath BulletCollision BulletDynamics assimp imgui)
        target_compile_options(${lib} PRIVATE $<$<CONFIG:Debug>:-g0>)
    endforeach()
endif()
