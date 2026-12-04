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
)

install(TARGETS Sims4GameWriter
    RUNTIME DESTINATION ${GraphicsRulesMaker_INSTALL_PLUGIN_DIR}
    LIBRARY DESTINATION ${GraphicsRulesMaker_INSTALL_PLUGIN_DIR}
    COMPONENT application
)
