cmake_minimum_required(VERSION 3.25)

# The repository's one version; release.yml fails unless the tag is v<this>.
project(personal_ai_shared VERSION 0.0.0 LANGUAGES CXX)

# One target per module, in cpp/<module>/, named shared_<module> with the alias shared::<module>.
# Apps fetch this folder and link only what they use:
#   FetchContent_Declare(personal_ai_shared
#       GIT_REPOSITORY https://github.com/RangelReale/personal-ai-shared.git
#       GIT_TAG v0.1.0
#       SOURCE_SUBDIR cpp)
#   FetchContent_MakeAvailable(personal_ai_shared)
#   target_link_libraries(myapp PRIVATE shared::update_check)
# As a subproject it uses the app's Qt and builds no tests.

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

# The oldest Qt the modules support; apps may use any newer Qt 6.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core)

if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
endif()

# Modules, one line each:
# add_subdirectory(update_check)
