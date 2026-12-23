# For Recomp builds inside the Flatpak
get_filename_component(CMAKE_SYSROOT "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
# Use the SDL beside this file instead of downloading and building it
set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE ALWAYS)
