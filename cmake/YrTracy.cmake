# Tracy 剖析器接入（仅在 YR_ENABLE_TRACY=ON 时由根 CMakeLists.txt 引入）。
# 四级查找顺序：YR_TRACY_SOURCE_DIR -> third_party/tracy -> find_package(Tracy) -> FetchContent。

include_guard(GLOBAL)

set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
set(TRACY_ON_DEMAND ${YR_TRACY_ON_DEMAND} CACHE BOOL "" FORCE)
set(TRACY_STATIC ON CACHE BOOL "" FORCE)

if(YR_TRACY_SOURCE_DIR AND EXISTS "${YR_TRACY_SOURCE_DIR}/CMakeLists.txt")
    add_subdirectory("${YR_TRACY_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/tracy" EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_SOURCE_DIR}/third_party/tracy/CMakeLists.txt")
    add_subdirectory("${CMAKE_SOURCE_DIR}/third_party/tracy" EXCLUDE_FROM_ALL)
else()
    find_package(Tracy QUIET)
    if(NOT Tracy_FOUND AND NOT TARGET Tracy::TracyClient AND NOT TARGET TracyClient)
        include(FetchContent)
        FetchContent_Declare(tracy
            GIT_REPOSITORY https://github.com/wolfpld/tracy.git
            GIT_TAG "${YR_TRACY_GIT_TAG}"
            GIT_SHALLOW TRUE
            SYSTEM)
        FetchContent_MakeAvailable(tracy)
    endif()
endif()

if(TARGET TracyClient)
    get_target_property(_yr_tracy_imported TracyClient IMPORTED)
    get_target_property(_yr_tracy_aliased TracyClient ALIASED_TARGET)
    if(NOT _yr_tracy_imported AND NOT _yr_tracy_aliased)
        # 直接透传 yr_base_flags 的编译/链接属性而非 target_link_libraries(PRIVATE yr_base_flags)，
        # 避免 Tracy 上游 install(EXPORT "TracyConfig") 与 export() 因 yr_base_flags 未导出而报错。
        get_target_property(_yr_base_features yr_base_flags INTERFACE_COMPILE_FEATURES)
        if(_yr_base_features)
            target_compile_features(TracyClient PRIVATE ${_yr_base_features})
        endif()
        get_target_property(_yr_base_copts yr_base_flags INTERFACE_COMPILE_OPTIONS)
        if(_yr_base_copts)
            target_compile_options(TracyClient PRIVATE ${_yr_base_copts})
        endif()
        get_target_property(_yr_base_lopts yr_base_flags INTERFACE_LINK_OPTIONS)
        if(_yr_base_lopts)
            target_link_options(TracyClient PRIVATE ${_yr_base_lopts})
        endif()
        get_target_property(_yr_tracy_inc TracyClient INTERFACE_INCLUDE_DIRECTORIES)
        if(_yr_tracy_inc)
            set_property(TARGET TracyClient APPEND PROPERTY
                INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_yr_tracy_inc}")
        endif()
        if(NOT TARGET Tracy::TracyClient)
            add_library(Tracy::TracyClient ALIAS TracyClient)
        endif()
    endif()
endif()

if(NOT TARGET Tracy::TracyClient)
    message(FATAL_ERROR "YR_ENABLE_TRACY=ON，但未能解析到 Tracy::TracyClient target")
endif()
