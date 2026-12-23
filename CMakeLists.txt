cmake_minimum_required(VERSION 3.22)

project(dot-dm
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
    message(FATAL_ERROR "dot-dm needs libpam")
endif()

set(DM_HELPER_PATH ${CMAKE_INSTALL_FULL_LIBEXECDIR}/dot-dm-helper)
set(DM_SESSION_WRAPPER ${CMAKE_INSTALL_FULL_LIBEXECDIR}/dot-dm-session)

add_library(dot-dm-common STATIC common/wire.cpp)
target_link_libraries(dot-dm-common PUBLIC Orbital::ToolkitBase)

add_executable(dot-dm
    daemon/backgrounds.cpp
    daemon/config.cpp
    daemon/daemon.cpp
    daemon/greeterserver.cpp
    daemon/helperprocess.cpp
    daemon/main.cpp
    daemon/sessions.cpp
    daemon/state.cpp
    daemon/terminal.cpp
)
target_compile_definitions(dot-dm PRIVATE
    DM_HELPER_PATH="${DM_HELPER_PATH}"
    DM_SESSION_WRAPPER="${DM_SESSION_WRAPPER}"
)
target_link_libraries(dot-dm PRIVATE dot-dm-common)

# No event loop and no threads: PAM modules and the session's fork run here.
add_executable(dot-dm-helper helper/main.cpp)
target_link_libraries(dot-dm-helper PRIVATE dot-dm-common ${PAM_LIBRARY})

install(TARGETS dot-dm DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS dot-dm-helper DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(PROGRAMS data/dot-dm-session DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES data/dot-dm.service DESTINATION /usr/lib/systemd/system)
install(FILES data/dot-dm.pam DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/pam.d
        RENAME dot-dm)
install(FILES data/dot-dm-greeter.pam DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/pam.d
        RENAME dot-dm-greeter)
install(FILES data/org.orbital.DisplayManager.conf
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/system.d)
foreach(unit pipewire.socket pipewire.service pipewire-pulse.socket pipewire-pulse.service
        wireplumber.service filter-chain.service)
    install(FILES data/no-greeter-audio.conf
            DESTINATION /usr/lib/systemd/user/${unit}.d
            RENAME dot-dm.conf)
endforeach()

dot_add_translations(dot-dm SOURCES daemon helper)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
