cmake_minimum_required(VERSION 3.25)

# The repository's one version; release.yml fails unless the tag is v<this>.
project(personal_ai_shared VERSION 0.1.0 LANGUAGES CXX)

# A neutral container: one module per folder, cpp/<module>/, building the target
# shared_<module> with the alias shared::<module> (hyphens become underscores). This file finds
# no package of its own; each module finds exactly what it needs (Qt 6.10 or newer, C++20 through
# target_compile_features).
#
# Each module has an option PAS_BUILD_<MODULE> (PAS_BUILD_UPDATE_CHECK). Built on its own (for
# development) every module is ON; fetched by an app every module is OFF, and the app turns on
# the ones it links. A module's dependencies on other modules turn on with it.
#   set(PAS_BUILD_UPDATE_CHECK ON)
#   FetchContent_Declare(personal_ai_shared
#       GIT_REPOSITORY https://github.com/RangelReale/personal-ai-shared.git
#       GIT_TAG v0.1.0
#       SOURCE_SUBDIR cpp)
#   FetchContent_MakeAvailable(personal_ai_shared)
#   target_link_libraries(myapp PRIVATE shared::update_check)

if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    # The presets name Qt's folder below a root in aqtinstall's layout, for example
    # 6.10.3/msvc2022_64. The root is the QT_ROOT environment variable, for a Qt folder that
    # several projects share, or else cpp/.qt/. scripts/setup.* download Qt into the same root.
    if(SHARED_QT_SUBDIR)
        if(NOT "$ENV{QT_ROOT}" STREQUAL "")
            file(TO_CMAKE_PATH "$ENV{QT_ROOT}" shared_qt_root)
        else()
            set(shared_qt_root "${CMAKE_CURRENT_SOURCE_DIR}/.qt")
        endif()
        list(PREPEND CMAKE_PREFIX_PATH "${shared_qt_root}/${SHARED_QT_SUBDIR}")
    endif()

    include(CTest)
endif()

# Modules build their tests only when this is the top-level project.
if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
    set(PAS_TESTS ON)
else()
    set(PAS_TESTS OFF)
endif()

# pas_module(<module> [DEPENDS <module>...]): declares a module and its option.
function(pas_module name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "DEPENDS")
    string(TOUPPER "${name}" upper)
    string(REPLACE "-" "_" upper "${upper}")
    option(PAS_BUILD_${upper} "Build the ${name} module" ${PROJECT_IS_TOP_LEVEL})
    set_property(GLOBAL APPEND PROPERTY PAS_MODULES "${name}")
    set_property(GLOBAL PROPERTY PAS_DEPENDS_${upper} "${arg_DEPENDS}")
endfunction()

# Adds <module> after the modules it depends on, once.
function(pas_add name)
    string(TOUPPER "${name}" upper)
    string(REPLACE "-" "_" upper "${upper}")
    get_property(added GLOBAL PROPERTY PAS_ADDED_${upper})
    if(added)
        return()
    endif()
    set_property(GLOBAL PROPERTY PAS_ADDED_${upper} ON)
    get_property(depends GLOBAL PROPERTY PAS_DEPENDS_${upper})
    foreach(dep IN LISTS depends)
        pas_add("${dep}")
    endforeach()
    add_subdirectory("${name}")
endfunction()

# Modules, one line each (pas_module(<module> DEPENDS <other>) when one uses another):
pas_module(update-check)

get_property(pas_modules GLOBAL PROPERTY PAS_MODULES)
foreach(module IN LISTS pas_modules)
    string(TOUPPER "${module}" upper)
    string(REPLACE "-" "_" upper "${upper}")
    if(PAS_BUILD_${upper})
        pas_add("${module}")
    endif()
endforeach()
