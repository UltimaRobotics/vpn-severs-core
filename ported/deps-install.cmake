cmake_minimum_required(VERSION 3.15)

include(ExternalProject)

# Where dependencies will be installed locally
set(DEPS_INSTALL_DIR ${CMAKE_BINARY_DIR}/deps)
file(MAKE_DIRECTORY ${DEPS_INSTALL_DIR})

# Check Protobuf
find_package(Protobuf QUIET)
if(NOT Protobuf_FOUND)
    message(STATUS "Protobuf not found — cloning and building from source")
    ExternalProject_Add(
        protobuf_ep
        GIT_REPOSITORY https://github.com/protocolbuffers/protobuf.git
        GIT_TAG v3.21.12
        PREFIX ${CMAKE_BINARY_DIR}/protobuf
        CMAKE_ARGS 
            -DCMAKE_INSTALL_PREFIX=${DEPS_INSTALL_DIR}
            -Dprotobuf_BUILD_TESTS=OFF
            -Dprotobuf_BUILD_SHARED_LIBS=ON
            -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        UPDATE_DISCONNECTED 1
    )
    # Set variables for the protobuf we're building
    set(Protobuf_DIR ${DEPS_INSTALL_DIR}/lib/cmake/protobuf)
    set(Protobuf_INCLUDE_DIR ${DEPS_INSTALL_DIR}/include)
    set(Protobuf_LIBRARY ${DEPS_INSTALL_DIR}/lib/libprotobuf.so)
    set(Protobuf_PROTOC_EXECUTABLE ${DEPS_INSTALL_DIR}/bin/protoc)
    
    # Create an imported target for the protobuf we're building
    add_library(protobuf::libprotobuf SHARED IMPORTED)
    set_target_properties(protobuf::libprotobuf PROPERTIES
        IMPORTED_LOCATION ${Protobuf_LIBRARY}
        INTERFACE_INCLUDE_DIRECTORIES ${Protobuf_INCLUDE_DIR}
    )
    add_dependencies(protobuf::libprotobuf protobuf_ep)
endif()

# Check gRPC - only after protobuf is handled
if(NOT Protobuf_FOUND)
    # Wait for protobuf to be built
    list(APPEND CMAKE_PREFIX_PATH ${DEPS_INSTALL_DIR})
    find_package(Protobuf REQUIRED)
endif()

find_package(gRPC QUIET)
if(NOT gRPC_FOUND)
    message(STATUS "gRPC not found — cloning and building from source")
    ExternalProject_Add(
        grpc_ep
        GIT_REPOSITORY https://github.com/grpc/grpc.git
        GIT_TAG v1.64.0
        PREFIX ${CMAKE_BINARY_DIR}/grpc
        CMAKE_ARGS 
            -DCMAKE_INSTALL_PREFIX=${DEPS_INSTALL_DIR}
            -DgRPC_INSTALL=ON
            -DgRPC_BUILD_TESTS=OFF
            -DgRPC_PROTOBUF_PROVIDER=package
            -DgRPC_ZLIB_PROVIDER=package
            -DgRPC_CARES_PROVIDER=package
            -DgRPC_SSL_PROVIDER=package
            -DgRPC_ABSL_PROVIDER=package
            -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        UPDATE_DISCONNECTED 1
        DEPENDS protobuf_ep
    )
    set(gRPC_DIR ${DEPS_INSTALL_DIR}/lib/cmake/grpc)
endif()

# Add local install dir to CMake search path
list(APPEND CMAKE_PREFIX_PATH ${DEPS_INSTALL_DIR})
