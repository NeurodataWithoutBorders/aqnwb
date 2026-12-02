cmake_minimum_required(VERSION 3.15)
if(POLICY CMP0167)
  cmake_policy(SET CMP0167 NEW)
endif()

cmake_policy(SET CMP0144 NEW)
include(cmake/prelude.cmake)

project(
    aqnwb
    VERSION 0.5.1
    DESCRIPTION "An API to acquire neurophysiology data in the NWB format"
    LANGUAGES CXX
)

include(cmake/project-is-top-level.cmake)
include(cmake/variables.cmake)

# ---- Declare library ----

add_library(
    aqnwb_aqnwb
    src/io/BaseIO.cpp
    src/Channel.cpp
    src/io/hdf5/HDF5IO.cpp
    src/io/hdf5/HDF5RecordingData.cpp
    src/io/hdf5/HDF5ArrayDataSetConfig.cpp
    src/io/RecordingObjects.cpp
    src/nwb/NWBFile.cpp
    src/nwb/RegisteredType.cpp
    src/nwb/base/BaseImage.cpp
    src/nwb/base/Images.cpp
    src/nwb/base/NWBData.cpp
    src/nwb/base/NWBDataInterface.cpp
    src/nwb/base/NWBContainer.cpp
    src/nwb/base/ProcessingModule.cpp
    src/nwb/base/TimeSeries.cpp
    src/nwb/device/Device.cpp
    src/nwb/ecephys/ElectricalSeries.cpp
    src/nwb/ecephys/SpikeEventSeries.cpp
    src/nwb/epoch/TimeIntervals.cpp
    src/nwb/event/EventsTable.cpp
    src/nwb/event/TimestampVectorData.cpp
    src/nwb/event/DurationVectorData.cpp
    src/nwb/file/ElectrodeGroup.cpp
    src/nwb/file/ElectrodesTable.cpp
    src/nwb/file/Subject.cpp
    src/nwb/misc/AnnotationSeries.cpp
    src/nwb/hdmf/base/Container.cpp
    src/nwb/hdmf/base/Data.cpp
    src/nwb/hdmf/table/DynamicTable.cpp
    src/nwb/hdmf/table/DynamicTableRegion.cpp
    src/nwb/hdmf/table/ElementIdentifiers.cpp
    src/nwb/hdmf/table/MeaningsTable.cpp
    src/nwb/hdmf/table/VectorData.cpp
    src/nwb/hdmf/table/VectorIndex.cpp
    src/spec/NamespaceRegistry.cpp
)

add_library(aqnwb::aqnwb ALIAS aqnwb_aqnwb)

include(GenerateExportHeader)
generate_export_header(
    aqnwb_aqnwb
    BASE_NAME aqnwb
    EXPORT_FILE_NAME export/aqnwb/aqnwb_export.hpp
    CUSTOM_CONTENT_FROM_VARIABLE pragma_suppress_c4251
)

if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(aqnwb_aqnwb PUBLIC SHARED_STATIC_DEFINE)
endif()

set_target_properties(
    aqnwb_aqnwb PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}"
    EXPORT_NAME aqnwb
    OUTPUT_NAME aqnwb
)

# ---- Link the static library as a whole archive ----
# Each neurodata_type class registers itself with the RegisteredType registry
# via a static initializer. When linking a static library, the linker only
# includes the object files of classes that the application references, so
# the other types are not registered and cannot be created when reading a
# file. Linking the whole archive includes all of them. Turn the option off to
# link only the classes that the application uses (smaller applications);
# other types are then read as generic Container or Data objects with
# RegisteredType::create(path, io, true).
option(AQNWB_LINK_WHOLE_ARCHIVE
       "Link the static AqNWB library as a whole archive, such that all neurodata_types are registered"
       ON)
if(NOT BUILD_SHARED_LIBS AND AQNWB_LINK_WHOLE_ARCHIVE)
  if(APPLE)
    target_link_options(aqnwb_aqnwb INTERFACE
        "LINKER:-force_load,$<TARGET_FILE:aqnwb::aqnwb>")
  elseif(MSVC)
    target_link_options(aqnwb_aqnwb INTERFACE
        "/WHOLEARCHIVE:$<TARGET_FILE:aqnwb::aqnwb>")
  else()
    target_link_options(aqnwb_aqnwb INTERFACE
        "LINKER:--whole-archive" "$<TARGET_FILE:aqnwb::aqnwb>"
        "LINKER:--no-whole-archive")
  endif()
endif()
message(STATUS "AqNWB whole-archive linking (AQNWB_LINK_WHOLE_ARCHIVE): ${AQNWB_LINK_WHOLE_ARCHIVE}")

target_include_directories(
    aqnwb_aqnwb ${warning_guard}
    PUBLIC
    "\$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
)

target_include_directories(
    aqnwb_aqnwb ${warning_guard}
    PUBLIC
    "\$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>"
)

target_include_directories(
    aqnwb_aqnwb SYSTEM
    PUBLIC
    "\$<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/export>"
)

# Allow user to select C++ standard (default 17, minimum 17, restricted to known values)
set(AQNWB_CXX_STANDARD "17" CACHE STRING "C++ standard to use")
set_property(CACHE AQNWB_CXX_STANDARD PROPERTY STRINGS "17" "20" "23")

if(AQNWB_CXX_STANDARD LESS 17)
  message(FATAL_ERROR "AQNWB_CXX_STANDARD must be 17 or greater")
endif()
if(NOT AQNWB_CXX_STANDARD MATCHES "^(17|20|23)$")
  message(FATAL_ERROR "AQNWB_CXX_STANDARD must be one of: 17, 20, 23")
endif()
set_target_properties(aqnwb_aqnwb PROPERTIES
  CXX_STANDARD ${AQNWB_CXX_STANDARD}
  CXX_STANDARD_REQUIRED ON
)

target_compile_definitions(aqnwb_aqnwb PUBLIC AQNWB_CXX_STANDARD=${AQNWB_CXX_STANDARD})

# ---- Optional modules for neurodata_types ----
# Each module adds the classes of a group of neurodata_types (e.g., optical
# physiology). Disabling a module removes its classes from the library and the
# installed headers. Files with these types can still be read, but the objects
# are represented by the generic Container and Data classes.
option(AQNWB_ENABLE_IMAGE "Build support for image neurodata_types (nwb/image, e.g., ImageSeries)" ON)
option(AQNWB_ENABLE_OPHYS "Build support for optical physiology (nwb/ophys, requires AQNWB_ENABLE_IMAGE)" ON)

# The optical physiology types build on the image types
if(AQNWB_ENABLE_OPHYS AND NOT AQNWB_ENABLE_IMAGE)
  message(STATUS "AQNWB_ENABLE_OPHYS requires the image module, enabling AQNWB_ENABLE_IMAGE")
  set(AQNWB_ENABLE_IMAGE ON)
endif()

if(AQNWB_ENABLE_IMAGE)
  target_sources(
      aqnwb_aqnwb PRIVATE
      src/nwb/image/GrayscaleImage.cpp
      src/nwb/image/ImageMaskSeries.cpp
      src/nwb/image/ImageSeries.cpp
      src/nwb/image/IndexSeries.cpp
      src/nwb/image/OpticalSeries.cpp
      src/nwb/image/RGBAImage.cpp
      src/nwb/image/RGBImage.cpp
  )
  target_compile_definitions(aqnwb_aqnwb PUBLIC AQNWB_HAS_IMAGE)
endif()
message(STATUS "AqNWB image module (AQNWB_ENABLE_IMAGE): ${AQNWB_ENABLE_IMAGE}")

if(AQNWB_ENABLE_OPHYS)
  target_sources(
      aqnwb_aqnwb PRIVATE
      src/nwb/ophys/CorrectedImageStack.cpp
      src/nwb/ophys/MotionCorrection.cpp
      src/nwb/ophys/DfOverF.cpp
      src/nwb/ophys/Fluorescence.cpp
      src/nwb/ophys/ImageSegmentation.cpp
      src/nwb/ophys/ImagingPlane.cpp
      src/nwb/ophys/OnePhotonSeries.cpp
      src/nwb/ophys/OphysUtils.cpp
      src/nwb/ophys/OpticalChannel.cpp
      src/nwb/ophys/PlaneSegmentation.cpp
      src/nwb/ophys/RoiResponseSeries.cpp
      src/nwb/ophys/TwoPhotonSeries.cpp
  )
  target_compile_definitions(aqnwb_aqnwb PUBLIC AQNWB_HAS_OPHYS)
endif()
message(STATUS "AqNWB optical physiology module (AQNWB_ENABLE_OPHYS): ${AQNWB_ENABLE_OPHYS}")

option(AQNWB_ENABLE_OGEN "Build support for optogenetics (ogen neurodata_types)" ON)

if(AQNWB_ENABLE_OGEN)
  target_sources(
      aqnwb_aqnwb PRIVATE
      src/nwb/ogen/OgenUtils.cpp
      src/nwb/ogen/OptogeneticSeries.cpp
      src/nwb/ogen/OptogeneticStimulusSite.cpp
  )
  target_compile_definitions(aqnwb_aqnwb PUBLIC AQNWB_HAS_OGEN)
endif()
message(STATUS "AqNWB optogenetics module (AQNWB_ENABLE_OGEN): ${AQNWB_ENABLE_OGEN}")

# ---- Optional remfile VFD for reading remote files over HTTP(S) ----
# remfile provides an HDF5 virtual file driver that reads remote files with
# HTTP range requests and adaptive read-ahead caching. Unlike the ROS3 VFD,
# it does not require HDF5 to be built with ROS3 support.
set(aqnwb_use_remfile_default OFF)
option(AQNWB_USE_REMFILE "Enable reading remote files over HTTP(S) via the remfile VFD (requires libcurl)" ${aqnwb_use_remfile_default})

if(AQNWB_USE_REMFILE)
  find_package(CURL QUIET)
  if(NOT CURL_FOUND)
    message(STATUS "remfile VFD disabled: libcurl not found")
    set(AQNWB_USE_REMFILE OFF)
  endif()
endif()

if(AQNWB_USE_REMFILE)
  # Prefer an installed remfile package; otherwise fetch it from GitHub.
  # When fetched, remfile's own install rules run as part of this project's
  # install, so downstream consumers of the installed aqnwb package can
  # resolve the remfile::remfile target via find_dependency(remfile).
  find_package(remfile CONFIG QUIET)
  if(remfile_FOUND)
    message(STATUS "remfile VFD enabled (found installed remfile ${remfile_VERSION})")
  else()
    include(FetchContent)
    FetchContent_Declare(
        remfile
        GIT_REPOSITORY https://github.com/catalystneuro/remfile-cpp.git
        GIT_TAG v0.1.3
    )
    FetchContent_MakeAvailable(remfile)
    message(STATUS "remfile VFD enabled (fetched from GitHub)")
  endif()
  target_compile_definitions(aqnwb_aqnwb PUBLIC AQNWB_HAVE_REMFILE_VFD)
  target_link_libraries(aqnwb_aqnwb PUBLIC remfile::remfile)
endif()

# ---- Additional libraries needed ----
find_package(HDF5 REQUIRED COMPONENTS CXX)

# Note: For HDF5, it should be sufficient to only link hdf5::hdf5_cpp.
#  However, FindHDF5 on MacOS creates UNKNOWN_LIBRARY imported targets
#  that break C++ exception handling. The solution is to be explicit
#  about including and linking. Furthermore, we include / link as public
#  because we want downstream users to also have access to the _same_ HDF5.
target_include_directories(aqnwb_aqnwb
    SYSTEM PUBLIC
        ${HDF5_INCLUDE_DIRS}
)

target_link_libraries(aqnwb_aqnwb
    PUBLIC
        ${HDF5_CXX_LIBRARIES}
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU>:stdc++fs>
        $<$<BOOL:${WIN32}>:bcrypt>
)

# ---- Install rules ----

if(NOT CMAKE_SKIP_INSTALL_RULES)
  include(cmake/install-rules.cmake)
endif()

# ---- Developer mode ----

if(NOT aqnwb_DEVELOPER_MODE)
  return()
elseif(NOT PROJECT_IS_TOP_LEVEL)
  message(
      AUTHOR_WARNING
      "Developer mode is intended for developers of aqnwb"
  )
endif()

include(cmake/dev-mode.cmake)
