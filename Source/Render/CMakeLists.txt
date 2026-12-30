file(GLOB_RECURSE RENDER_SOURCES CONFIGURE_DEPENDS "*.cpp")
file(GLOB_RECURSE RENDER_HEADERS CONFIGURE_DEPENDS "*.hpp")


add_library(
    Render STATIC
    ${RENDER_SOURCES}
    ${RENDER_HEADERS}
)

target_include_directories(
    Render PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(Render
    PUBLIC  Core
    PRIVATE Platform
    PRIVATE Libs
)