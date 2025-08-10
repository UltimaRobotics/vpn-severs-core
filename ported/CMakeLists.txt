cmake_minimum_required(VERSION 3.16)
project(VPNManager VERSION 1.0.0 LANGUAGES CXX)

# Include dependencies installation script
include(deps-install.cmake)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Set build type if not specified
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Add compiler flags
set(CMAKE_CXX_FLAGS "-Wall -Wextra")
set(CMAKE_CXX_FLAGS_DEBUG "-g")
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

# Find required packages
find_package(PkgConfig REQUIRED)
find_package(Protobuf REQUIRED)
find_package(gRPC REQUIRED)
find_package(OpenSSL REQUIRED)

# Paths
set(PROTO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/proto)
set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)

# Proto files
set(PROTO_FILES ${PROTO_DIR}/vpn_service.proto)
set(PROTO_SRCS ${CMAKE_CURRENT_BINARY_DIR}/vpn_service.pb.cc)
set(PROTO_HDRS ${CMAKE_CURRENT_BINARY_DIR}/vpn_service.pb.h)
set(GRPC_SRCS ${CMAKE_CURRENT_BINARY_DIR}/vpn_service.grpc.pb.cc)
set(GRPC_HDRS ${CMAKE_CURRENT_BINARY_DIR}/vpn_service.grpc.pb.h)

# Generate protobuf files
add_custom_command(
    OUTPUT ${PROTO_SRCS} ${PROTO_HDRS}
    COMMAND ${Protobuf_PROTOC_EXECUTABLE}
    ARGS --experimental_allow_proto3_optional
         --cpp_out=${CMAKE_CURRENT_BINARY_DIR}
         --proto_path=${PROTO_DIR}
         ${PROTO_FILES}
    DEPENDS ${PROTO_FILES}
    COMMENT "Generating protobuf sources"
)

# Generate gRPC files
add_custom_command(
    OUTPUT ${GRPC_SRCS} ${GRPC_HDRS}
    COMMAND ${Protobuf_PROTOC_EXECUTABLE}
    ARGS --experimental_allow_proto3_optional
         --grpc_out=${CMAKE_CURRENT_BINARY_DIR}
         --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
         --proto_path=${PROTO_DIR}
         ${PROTO_FILES}
    DEPENDS ${PROTO_FILES}
    COMMENT "Generating gRPC sources"
)

# Common colors library
add_library(colors STATIC ${SRC_DIR}/colors.cpp)
target_include_directories(colors PUBLIC ${SRC_DIR})

# OpenVPN Manager library
add_library(openvpn_manager_lib STATIC ${SRC_DIR}/openvpn_manager.cpp)
target_include_directories(openvpn_manager_lib PUBLIC ${SRC_DIR})
target_link_libraries(openvpn_manager_lib colors)

# IKEv2 Manager library
add_library(ikev2_manager_lib STATIC ${SRC_DIR}/ikev2_manager.cpp)
target_include_directories(ikev2_manager_lib PUBLIC ${SRC_DIR})
target_link_libraries(ikev2_manager_lib colors)

# Protobuf/gRPC library
add_library(vpn_proto STATIC ${PROTO_SRCS} ${GRPC_SRCS})
target_include_directories(vpn_proto PUBLIC ${CMAKE_CURRENT_BINARY_DIR} ${SRC_DIR})
target_link_libraries(vpn_proto
    ${Protobuf_LIBRARIES}
    gRPC::grpc++
    gRPC::grpc++_reflection
)

# Executables
add_executable(openvpn-manager ${SRC_DIR}/main.cpp)
target_link_libraries(openvpn-manager openvpn_manager_lib colors ${CMAKE_DL_LIBS})

add_executable(ikev2-manager ${SRC_DIR}/ikev2main.cpp)
target_link_libraries(ikev2-manager ikev2_manager_lib colors ${CMAKE_DL_LIBS})

add_executable(vpn-grpc-server ${SRC_DIR}/vpn_grpc_server.cpp)
target_link_libraries(vpn-grpc-server
    vpn_proto
    openvpn_manager_lib
    ikev2_manager_lib
    colors
    ${Protobuf_LIBRARIES}
    gRPC::grpc++
    gRPC::grpc++_reflection
    ${CMAKE_DL_LIBS}
)

add_executable(generic-vpn-client ${SRC_DIR}/generic_vpn_main.cpp)
target_link_libraries(generic-vpn-client
    vpn_proto
    ${Protobuf_LIBRARIES}
    gRPC::grpc++
    ${CMAKE_DL_LIBS}
)

# Output directories
set_target_properties(openvpn-manager ikev2-manager vpn-grpc-server generic-vpn-client
    PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)

# Install binaries
install(TARGETS openvpn-manager ikev2-manager vpn-grpc-server generic-vpn-client
    RUNTIME DESTINATION bin
)

# Install example configs (if they exist)
install(FILES sample-config.json sample-ikev2-server.conf
    DESTINATION etc/vpn-manager
    OPTIONAL
)

# Install scripts (if they exist)
install(PROGRAMS create-client-openvpn.sh start_grpc_demo.sh
    DESTINATION bin
    OPTIONAL
)

# Custom build groups
add_custom_target(all-managers
    DEPENDS openvpn-manager ikev2-manager
    COMMENT "Build all VPN managers"
)

add_custom_target(grpc-services
    DEPENDS vpn-grpc-server generic-vpn-client
    COMMENT "Build gRPC server & client"
)

# Clean generated protobuf/gRPC files
add_custom_target(clean-generated
    COMMAND ${CMAKE_COMMAND} -E remove -f
        ${PROTO_SRCS} ${PROTO_HDRS} ${GRPC_SRCS} ${GRPC_HDRS}
    COMMENT "Cleaning generated protobuf/gRPC files"
)

# Tests
enable_testing()
add_custom_target(test-managers
    COMMAND ./openvpn-manager help
    COMMAND ./ikev2-manager help
    DEPENDS openvpn-manager ikev2-manager
    COMMENT "Testing VPN managers"
)

# Info
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "Project version: ${PROJECT_VERSION}")

