set(ENV{PATH} "$ENV{PATH};${DEPS}/qt/ucrt64/bin")
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Sql Svg Test)
set(CMAKE_AUTOMOC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui")
file(MAKE_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
set(qt_root "${DEPS}/qt/ucrt64")

# Keep the Qt runtime separate from WinLibs' console binaries.
file(GLOB qt_dlls "${qt_root}/bin/*.dll")
file(COPY ${qt_dlls} "${CMAKE_BINARY_DIR}/bin/SDL2.dll" "${CMAKE_BINARY_DIR}/bin/libvpx-1.dll"
     DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
foreach(plugin IN ITEMS platforms/qwindows.dll sqldrivers/qsqlite.dll)
    configure_file("${qt_root}/share/qt6/plugins/${plugin}"
                   "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${plugin}" COPYONLY)
endforeach()
file(WRITE "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/qt.conf" "[Paths]\nPrefix=.\nPlugins=.\n")

add_library(bupt_ui STATIC
    Domain.cpp Design.cpp Theme.cpp CallWorker.cpp Directory.cpp ../storage/Store.cpp
    Diagnostics.h SignalView.cpp QualityView.cpp Settings.cpp CallPane.cpp
    MainWindow.cpp Shell.cpp)
target_include_directories(bupt_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bupt_ui PUBLIC bupt_core Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Svg)
target_compile_options(bupt_ui PRIVATE -Wall -Wextra -Wpedantic)
enable_language(RC)
qt_add_executable(bupt_gui WIN32 main.cpp brand.rc)
target_link_libraries(bupt_gui PRIVATE bupt_ui)
set_target_properties(bupt_gui PROPERTIES OUTPUT_NAME "BUPT-Talk")

add_executable(gui-test EXCLUDE_FROM_ALL ../../tests/ui/GuiTest.cpp ../../tests/ui/LoopbackPdu.cpp)
target_link_libraries(gui-test PRIVATE bupt_ui Qt6::Test pjlib)
target_link_options(gui-test PRIVATE -Wl,--wrap=pj_sock_sendto -Wl,--wrap=pj_sock_recvfrom)
add_dependencies(gui-test bupt-call)
