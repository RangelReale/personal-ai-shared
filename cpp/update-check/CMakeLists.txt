# update-check: shared::update_check. Needs Qt Core and Network only.
find_package(Qt6 6.10 REQUIRED COMPONENTS Core Network)

add_library(shared_update_check STATIC
    include/shared/update_check.h
    src/log.h
    src/fetch.h
    src/fetch.cpp
    src/update_check.cpp
    src/changelog.cpp
    src/checker.cpp)
add_library(shared::update_check ALIAS shared_update_check)

set_target_properties(shared_update_check PROPERTIES AUTOMOC ON)
target_compile_features(shared_update_check PUBLIC cxx_std_20)
target_include_directories(shared_update_check PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(shared_update_check PUBLIC Qt6::Core Qt6::Network)

if(PAS_TESTS)
    add_subdirectory(tests)
endif()
