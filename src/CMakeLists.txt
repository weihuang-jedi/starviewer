cmake_minimum_required(VERSION 3.10)
project(starviewer VERSION 1.0 LANGUAGES CXX Fortran)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_STANDARD 11)

# Developer options (both OFF by default, so the default build is unchanged)
#   -DSV_SANITIZE=ON     AddressSanitizer + UndefinedBehaviorSanitizer for every target
#   -DSV_BUILD_TESTS=ON  build src/tests (sv_tests), run with ctest
option(SV_SANITIZE "Build with -fsanitize=address,undefined" OFF)
option(SV_BUILD_TESTS "Build the sv_tests unit tests (ctest)" OFF)

if(SV_SANITIZE)
    set(SV_SANITIZE_FLAGS "-fsanitize=address,undefined -fno-omit-frame-pointer")
    foreach(lang CXX C Fortran)
        set(CMAKE_${lang}_FLAGS "${CMAKE_${lang}_FLAGS} ${SV_SANITIZE_FLAGS}")
    endforeach()
    foreach(kind EXE SHARED MODULE)
        set(CMAKE_${kind}_LINKER_FLAGS "${CMAKE_${kind}_LINKER_FLAGS} ${SV_SANITIZE_FLAGS}")
    endforeach()
endif()

# NetCDF is normally passed in by bld.sh / sv-container.sh (-DNetCDF_*). Fall back to a
# plain library search so a bare "cmake -S src -B <dir>" (sanitizer/test builds) also links.
if(NOT NetCDF_LIBRARIES)
    find_library(SV_NETCDF_C_LIB NAMES netcdf)
    find_library(SV_NETCDF_CXX_LIB NAMES netcdf_c++4 netcdf-cxx4)
    if(SV_NETCDF_C_LIB)
        set(NetCDF_LIBRARIES ${SV_NETCDF_C_LIB})
        if(SV_NETCDF_CXX_LIB)
            list(APPEND NetCDF_LIBRARIES ${SV_NETCDF_CXX_LIB})
        endif()
        message(STATUS "NetCDF_LIBRARIES not given, using ${NetCDF_LIBRARIES}")
    endif()
endif()
if(NOT NetCDF_INCLUDE_DIRS)
    find_path(SV_NETCDF_INCLUDE_DIR NAMES netcdf.h)
    if(SV_NETCDF_INCLUDE_DIR)
        set(NetCDF_INCLUDE_DIRS ${SV_NETCDF_INCLUDE_DIR})
    endif()
endif()

find_package(GDAL REQUIRED)
# Add this so every sub-directory knows where GDAL is regardless of linking
include_directories(${GDAL_INCLUDE_DIRS})

# Find Qt5
find_package(Qt5 REQUIRED COMPONENTS Core Widgets Gui)

# Note: In some systems, it's 'Qt5OpenGL', not just 'OpenGL' inside Widgets.
#find_package(Qt5 COMPONENTS Widgets OpenGL REQUIRED)
#target_link_libraries(geometry PRIVATE Qt5::Widgets Qt5::OpenGL)

# Subdirectories
add_subdirectory(geometry)
add_subdirectory(shared)
add_subdirectory(ncreader)
add_subdirectory(leveler)
add_subdirectory(spreadsheet)
add_subdirectory(coastline)
add_subdirectory(stateboundary)
add_subdirectory(topography)
add_subdirectory(picking)
add_subdirectory(contour)
add_subdirectory(marchingCube)
add_subdirectory(marchTetrahedron)
add_subdirectory(view)
add_subdirectory(control)
add_subdirectory(translator)
add_subdirectory(widget)
add_subdirectory(windvector)
add_subdirectory(trajectory)
add_subdirectory(lic)
add_subdirectory(mpidemo)
add_subdirectory(ufs)
add_subdirectory(ufsincr)
add_subdirectory(eagle)
add_subdirectory(eaglelam)
add_subdirectory(eagleglobal)
add_subdirectory(main)

if(SV_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
