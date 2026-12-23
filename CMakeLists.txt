cmake_minimum_required(VERSION 3.22)

project(orbital-dm
    VERSION 1.0
    DESCRIPTION "Dot display manager"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)
option(BUILD_TESTING "Build the test suite" OFF)
include(CTest)

find_package(OrbitalToolkit REQUIRED)
find_library(PAM_LIBRARY pam)
if(NOT PAM_LIBRARY)
    message(FATAL_ERROR "orbital-dm needs libpam")
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBDRM REQUIRED IMPORTED_TARGET libdrm)

set(DM_HELPER_PATH ${CMAKE_INSTALL_FULL_LIBEXECDIR}/orbital-dm-helper)
set(DM_SESSION_WRAPPER ${CMAKE_INSTALL_FULL_LIBEXECDIR}/orbital-dm-session)

add_library(orbital-dm-common STATIC common/wire.cpp)
target_link_libraries(orbital-dm-common PUBLIC Orbital::ToolkitBase)

add_executable(orbital-dm
    daemon/backgrounds.cpp
    daemon/config.cpp
    daemon/daemon.cpp
    daemon/greeterserver.cpp
    daemon/helperprocess.cpp
    daemon/main.cpp
    daemon/sessions.cpp
    daemon/splashframe.cpp
    daemon/state.cpp
    daemon/terminal.cpp
)
target_compile_definitions(orbital-dm PRIVATE
    DM_HELPER_PATH="${DM_HELPER_PATH}"
    DM_SESSION_WRAPPER="${DM_SESSION_WRAPPER}"
)
target_link_libraries(orbital-dm PRIVATE orbital-dm-common PkgConfig::LIBDRM)

# No event loop and no threads: PAM modules and the session's fork run here.
add_executable(orbital-dm-helper helper/main.cpp)
target_link_libraries(orbital-dm-helper PRIVATE orbital-dm-common ${PAM_LIBRARY})

install(TARGETS orbital-dm DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS orbital-dm-helper DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(PROGRAMS data/orbital-dm-session DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES data/orbital-dm.service DESTINATION /usr/lib/systemd/system)
install(FILES data/orbital-dm.pam DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/pam.d
        RENAME orbital-dm)
install(FILES data/orbital-dm-greeter.pam DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/pam.d
        RENAME orbital-dm-greeter)
install(FILES data/org.orbital.DisplayManager.conf
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/system.d)
foreach(unit pipewire.socket pipewire.service pipewire-pulse.socket pipewire-pulse.service
        wireplumber.service filter-chain.service)
    install(FILES data/no-greeter-audio.conf
            DESTINATION /usr/lib/systemd/user/${unit}.d
            RENAME orbital-dm.conf)
endforeach()

dot_add_translations(orbital-dm SOURCES daemon helper)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
