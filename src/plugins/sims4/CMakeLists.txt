cmake_minimum_required(VERSION 3.24)
project(Sims4GameWriter)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(GraphicsRulesMaker REQUIRED)

graphicsrulesmaker_add_plugin(Sims4GameWriter
    sims4settings.cpp
    sims4gamewriter.cpp
    sgrutils.cpp
)

install(TARGETS Sims4GameWriter
    RUNTIME DESTINATION ${GraphicsRulesMaker_INSTALL_PLUGIN_DIR}
    LIBRARY DESTINATION ${GraphicsRulesMaker_INSTALL_PLUGIN_DIR}
    COMPONENT application
)

if(BUILD_TESTING)
    add_executable(Sims4SgrUtilsTests
        ../../../tests/sims4_sgrutils_tests.cpp
        sgrutils.cpp
    )
    target_include_directories(Sims4SgrUtilsTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(Sims4SgrUtilsTests PRIVATE
        SIMS4_GRAPHICSRULES_FIXTURE="${CMAKE_SOURCE_DIR}/GraphicsRules.sgr"
        SIMS4_COMMONRULES_FIXTURE="${CMAKE_SOURCE_DIR}/Ts4CommonRules.sgr"
    )
    if(WITH_QT5)
        target_link_libraries(Sims4SgrUtilsTests PRIVATE Qt5::Core)
    else()
        target_link_libraries(Sims4SgrUtilsTests PRIVATE Qt6::Core)
    endif()
    add_test(NAME Sims4SgrUtilsTests COMMAND Sims4SgrUtilsTests)
endif()
