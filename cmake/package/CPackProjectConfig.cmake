#**************************************************************#
#Edition:
#**  25/12/2026 by Tsukini
#
#File Name:
#**  CPackProjectConfig.cmake
#
#File Description:
#**  Read by CPack for each generator: install prefix of the
#**  Arch packages (RPM and DEB have /usr by default)
#**************************************************************#

if(CPACK_GENERATOR STREQUAL "External")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr") # the External generator installs at the root by default
endif()
