#
#
# CMAKE file for YASDI
#
#

CMAKE_MINIMUM_REQUIRED(VERSION 3.20)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

#
# Define some build options
#
OPTION( YASDI_DRIVER_SERIAL  "Building the Serial driver"                 on)
OPTION( YASDI_DRIVER_IP      "Building the Ethernet/UDP driver"           on)

OPTION( YASDI_UNITTEST       "Building the software unit tests"          off)
OPTION( YASDI_DEBUG_OUTPUT   "Building YASDI with debug output"           off)
#OPTION( YASDI_DRIVER_BT      "Building the Bluetooth driver"             off)
#OPTION( YASDI_CPPMASTERLIB   "Building the c++ language mapping library" off)

# Hide some options
MARK_AS_ADVANCED(YASDI_DEBUG_OUTPUT)

MARK_AS_ADVANCED(YASDI_UNITTEST)
MARK_AS_ADVANCED(EXECUTABLE_OUTPUT_PATH)
MARK_AS_ADVANCED(LIBRARY_OUTPUT_PATH)

PROJECT(yasdi C)

# Legacy Amiga-style list sentinels alias TMinList as TMinNode.
# Keep this explicit until the list representation can be migrated safely.
if(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
   add_compile_options(-fno-strict-aliasing)
endif()

# Experimental use of testing code here
ENABLE_TESTING()



#
# Main Version from YASDI
#
SET(LIB_YASDI_VER1 1) #Major version
SET(LIB_YASDI_VER2 8) #second major version
SET(LIB_YASDI_VER3 3) #patch number
SET(LIB_YASDI_VER4 0) #build number
SET(YASDI_VERSION ${LIB_YASDI_VER1}.${LIB_YASDI_VER2}.${LIB_YASDI_VER3} )
SET(YASDI_VERSION_FULL ${LIB_YASDI_VER1}.${LIB_YASDI_VER2}.${LIB_YASDI_VER3}Build${LIB_YASDI_VER4} )
MESSAGE(STATUS "Building YASDI Version '"
        ${YASDI_VERSION_FULL} "' (Copyright by SMA Solar Technology AG)")


#
# The source of YASDI core library 
#
set(yasdisrc   ../../smalib/getini.c 
               ../../libs/libyasdi.c
               ../../libs/libyasdi.h               
               ../../core/driver_layer.c 
               ../../core/byteorder.c
               ../../core/netpacket.c 
               ../../core/prot_layer.c
               ../../core/smadata_layer.c 
               ../../core/scheduler.c
               ../../core/defractionizer.c 
               ../../core/router.c
               ../../core/timer.c
               ../../core/tools.c 
               ../../core/repository.c 
               ../../core/fractionizer.c 
               ../../core/statistic_writer.c 
               ../../core/minqueue.c
               ../../core/minmap.c
               ../../core/mempool.c
               ../../core/iorequest.c
               ../../protocol/sunnynet.c 
               ../../protocol/smanet.c
			   ../../smalib/smadef.h
			   ../../include/os.h
)

#
# The source of YASDI master library 
#
set(yasdimaster_src 
               ../../libs/libyasdimaster.c
               ../../libs/libyasdimaster.h               
               ../../master/main.c
               ../../master/objman.c
               ../../master/netdevice.c
               ../../master/plant.c
               ../../master/netchannel.c
               ../../master/stateconfig.c
               ../../master/chanvalrepo.c
               ../../master/ysecurity.c
               ../../master/busevents.c
               ../../master/statereadchan.c
               ../../master/statewritechan.c
               ../../master/stateident.c
               ../../master/statedetection.c
               ../../master/mastercmd.c
)

#
# The IP/UDP Driver
#
set(ipdriver_src ../../driver/ip_generic.c)
if (WIN32)
   set( ipdriver_add_lib wsock32 )
endif (WIN32) 



#
# Build the serial driver (for the specific operating system)
#
if (WIN32)
   set(driv_ser_src ../../driver/serial_windows.c)
endif (WIN32) 
if (UNIX)
   set(driv_ser_src ../../driver/serial_posix.c)
   find_package(Threads REQUIRED)
   set(needed_libs ${CMAKE_DL_LIBS} Threads::Threads)
   # rt (=> for "aio")
endif (UNIX)


# These optional modules were not shipped in the SDK.
if(YASDI_DRIVER_BT OR YASDI_DRIVER_TCP OR YASDI_CPPMASTERLIB)
   message(FATAL_ERROR "The optional Bluetooth, TCP and C++ modules are not included in this SDK")
endif()

#
# The demo program "yasdishell"
#
set(shell_src ../../shell/CommonShellUIMain.c)


#
# The include directories...
#
include_directories(
            ${CMAKE_CURRENT_BINARY_DIR}/generated
            ../../include 
            ../../os 
            ../../core 
            ../../include 
            ../../smalib 
            ../../os 
            ../../protocol 
            ../../master 
            ../../libs 
            ../../libs++
            ./incprj 
)



#
# Link the right operating object module to the HAL layer 
#
if (UNIX)
   set(yasdisrc ${yasdisrc} ../../os/os_linux.c)
endif (UNIX)
if (WIN32)
   set(yasdisrc ${yasdisrc} ../../os/os_windows.c)
endif (WIN32)


#
# Unit tests
#
set (unittest_src ../../testunits/unittestmain.c)




#
# Do some GCC compiler specific things...
#
if (CMAKE_COMPILER_IS_GNUCC)
   # On GNUC systems, warn everything in one line (do not wrap line to use in eclipse)...
   set(CMAKE_C_FLAGS  "${CMAKE_C_FLAGS} -Wall -fmessage-length=0 ")
   if (APPLE)
      set(CMAKE_C_FLAGS  "${CMAKE_C_FLAGS} -fno-common") # needed! 
   endif (APPLE)
   if (WIN32)
      #
      # There are some problems compiling RC files with mingw on windows (with "windres")
      # So add windows RC support here...
      #
      ENABLE_LANGUAGE(RC)
      # Export all functions with "_" prefix...
      add_link_options(-Wl,--add-stdcall-alias -Wl,--enable-stdcall-fixup)
      # On Windows with GCC the version info seams not to work. Do it by hand here
      SET(version_info_rc ../../include/yasdi_version.rc)
      # shared libs are prefixed with "lib" on windows and gcc. Why? I don't want them. Remove prefix..
      SET( CMAKE_SHARED_LIBRARY_PREFIX "")

      #I want to export only some functions not all
      SET( yasdi_lib_def        ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/libyasdi.def )
      SET( yasdi_master_lib_def ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/libyasdimaster.def )
      
   endif(WIN32)   
endif(CMAKE_COMPILER_IS_GNUCC)


# set version into source (the file "ihnclude/version.h"...
CONFIGURE_FILE(${CMAKE_CURRENT_SOURCE_DIR}/../../include/version.h.in 
               ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h
                 @ONLY )

# configure main project file to make debug outputs at runtime or not...
IF (YASDI_DEBUG_OUTPUT)
   set (YASDI_DEBUG_OUTPUT "1")
ELSE (YASDI_DEBUG_OUTPUT)   
   set (YASDI_DEBUG_OUTPUT "0")
ENDIF (YASDI_DEBUG_OUTPUT)   
CONFIGURE_FILE(${CMAKE_CURRENT_SOURCE_DIR}/incprj/project.h.in 
               ${CMAKE_CURRENT_BINARY_DIR}/generated/project.h
               @ONLY )




#
# Build the libraries
#
add_library(yasdi            SHARED ${yasdisrc}        ${version_info_rc})
TARGET_LINK_LIBRARIES(yasdi  ${needed_libs}   )
SET_TARGET_PROPERTIES(yasdi PROPERTIES LINKER_LANGUAGE C)
if(APPLE)
   set(CMAKE_INSTALL_RPATH "@loader_path;@loader_path/../lib")
   set_target_properties(yasdi PROPERTIES INSTALL_RPATH "${CMAKE_INSTALL_RPATH}")
elseif(UNIX)
   set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
   set_target_properties(yasdi PROPERTIES INSTALL_RPATH "${CMAKE_INSTALL_RPATH}")
endif()

add_library(yasdimaster      SHARED ${yasdimaster_src} ${version_info_rc} )
TARGET_LINK_LIBRARIES(yasdimaster yasdi)
SET_TARGET_PROPERTIES(yasdimaster PROPERTIES LINKER_LANGUAGE C)

if (YASDI_DRIVER_IP)
add_library(yasdi_drv_ip     SHARED ${ipdriver_src}    ${version_info_rc})
TARGET_LINK_LIBRARIES(yasdi_drv_ip yasdi ${ipdriver_add_lib} )
SET_TARGET_PROPERTIES(yasdi_drv_ip PROPERTIES LINKER_LANGUAGE C)
endif()

if (YASDI_DRIVER_SERIAL)
add_library(yasdi_drv_serial SHARED ${driv_ser_src}    ${version_info_rc})
TARGET_LINK_LIBRARIES(yasdi_drv_serial yasdi)
SET_TARGET_PROPERTIES(yasdi_drv_serial PROPERTIES LINKER_LANGUAGE C)
endif()

add_executable(yasdishell           ${shell_src}       ${version_info_rc})
TARGET_LINK_LIBRARIES(yasdishell yasdimaster)
SET_TARGET_PROPERTIES(yasdishell PROPERTIES LINKER_LANGUAGE C)


if (YASDI_UNITTEST AND UNIX)
   add_executable(core_regression ../../testunits/core_regression.c)
   target_link_libraries(core_regression yasdi)
   add_test(NAME core_regression COMMAND core_regression)
   set_tests_properties(core_regression PROPERTIES ENVIRONMENT
      "DYLD_LIBRARY_PATH=$<TARGET_FILE_DIR:yasdi>;DYLD_FALLBACK_LIBRARY_PATH=$<TARGET_FILE_DIR:yasdi>;LD_LIBRARY_PATH=$<TARGET_FILE_DIR:yasdi>")
   if (TARGET yasdi_drv_serial)
      add_executable(lifecycle_regression ../../testunits/lifecycle_regression.c)
      target_link_libraries(lifecycle_regression yasdimaster yasdi)
      if(TARGET yasdi_drv_ip)
         target_compile_definitions(lifecycle_regression PRIVATE YASDI_TEST_IP)
      endif()
      add_test(NAME lifecycle_regression COMMAND lifecycle_regression)
      set_tests_properties(lifecycle_regression PROPERTIES TIMEOUT 30)
      set_tests_properties(lifecycle_regression PROPERTIES ENVIRONMENT
         "DYLD_LIBRARY_PATH=$<TARGET_FILE_DIR:yasdi>;DYLD_FALLBACK_LIBRARY_PATH=$<TARGET_FILE_DIR:yasdi>;LD_LIBRARY_PATH=$<TARGET_FILE_DIR:yasdi>")
      find_package(Python3 REQUIRED COMPONENTS Interpreter)
      add_test(NAME serial_smoke COMMAND ${Python3_EXECUTABLE}
         ${CMAKE_CURRENT_SOURCE_DIR}/../../testunits/serial_smoke.py
         $<TARGET_FILE_DIR:yasdishell>)
      set_tests_properties(serial_smoke PROPERTIES TIMEOUT 60)
      add_test(NAME serial_reconnect COMMAND ${Python3_EXECUTABLE}
         ${CMAKE_CURRENT_SOURCE_DIR}/../../testunits/serial_reconnect.py
         $<TARGET_FILE_DIR:yasdishell>)
      set_tests_properties(serial_reconnect PROPERTIES TIMEOUT 30)
   endif()
endif()


# Add verion infos to the libs...(seams not work with mingw 3.4 on windows)
SET_TARGET_PROPERTIES( yasdi            PROPERTIES VERSION  ${YASDI_VERSION} SOVERSION ${LIB_YASDI_VER1} )
SET_TARGET_PROPERTIES( yasdimaster      PROPERTIES VERSION  ${YASDI_VERSION} SOVERSION ${LIB_YASDI_VER1} )
foreach(driver yasdi_drv_ip yasdi_drv_serial)
   if(TARGET ${driver})
      SET_TARGET_PROPERTIES(${driver} PROPERTIES VERSION ${YASDI_VERSION} SOVERSION ${LIB_YASDI_VER1})
   endif()
endforeach()

#Test: Build MacOSX Framework
#SET_TARGET_PROPERTIES( yasdimaster      PROPERTIES FRAMEWORK TRUE )



# Add the Windows def files to export only some functions of the libs
IF(MINGW)
   target_sources(yasdi PRIVATE ${yasdi_lib_def})
   target_sources(yasdimaster PRIVATE ${yasdi_master_lib_def})
ENDIF(MINGW)


#
# Install roules
#
set(install_targets yasdishell yasdi yasdimaster)
foreach(driver yasdi_drv_ip yasdi_drv_serial)
   if(TARGET ${driver})
      list(APPEND install_targets ${driver})
   endif()
endforeach()
INSTALL(TARGETS ${install_targets}
  RUNTIME DESTINATION bin
  LIBRARY DESTINATION lib
  ARCHIVE DESTINATION lib
#  FRAMEWORK DESTINATION "/Library/Frameworks"
)
