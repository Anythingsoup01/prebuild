add_library(Test-Ext STATIC)

set_property(TARGET Test-Ext PROPERTY C_STANDARD 99)
target_sources(Test-Ext PRIVATE
src/multiple/test_multiple.c
src/test_single.c
)

target_include_directories(Test-Ext PRIVATE
include
${PROJECT_SOURCE_DIR}/include
)

target_link_libraries(Test-Ext
Threads::Threads
)

target_compile_definitions(Test-Ext PUBLIC
TEST_DEFINES
)

target_compile_definitions(Test-Ext PUBLIC ${GDEFINES})


