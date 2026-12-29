cmake_minimum_required(VERSION 3.10)
project(chassis_comms LANGUAGES CXX)

function(chassis_enable_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
  endif()
endfunction()

add_library(chassis_protocol STATIC src/protocol.cpp)
target_include_directories(chassis_protocol PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(chassis_protocol PUBLIC cxx_std_17)
set_target_properties(chassis_protocol PROPERTIES
  CXX_EXTENSIONS OFF
)
chassis_enable_warnings(chassis_protocol)

add_library(chassis_can_frame STATIC src/can_frame_codec.cpp)
target_link_libraries(chassis_can_frame PUBLIC chassis_protocol)
target_compile_features(chassis_can_frame PUBLIC cxx_std_17)
set_target_properties(chassis_can_frame PROPERTIES CXX_EXTENSIONS OFF)
chassis_enable_warnings(chassis_can_frame)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_protocol test/test_protocol.cpp)
  target_link_libraries(test_protocol PRIVATE chassis_protocol)
  target_compile_features(test_protocol PRIVATE cxx_std_17)
  set_target_properties(test_protocol PROPERTIES CXX_EXTENSIONS OFF)
  chassis_enable_warnings(test_protocol)
  add_test(NAME chassis_protocol_test COMMAND test_protocol)

  add_executable(test_udp_command test/test_udp_command.cpp)
  target_link_libraries(test_udp_command PRIVATE chassis_protocol)
  target_compile_features(test_udp_command PRIVATE cxx_std_17)
  set_target_properties(test_udp_command PROPERTIES CXX_EXTENSIONS OFF)
  chassis_enable_warnings(test_udp_command)
  add_test(NAME chassis_udp_command_test COMMAND test_udp_command)

  add_executable(test_can_frame test/test_can_frame.cpp)
  target_link_libraries(test_can_frame PRIVATE chassis_can_frame)
  target_compile_features(test_can_frame PRIVATE cxx_std_17)
  set_target_properties(test_can_frame PROPERTIES CXX_EXTENSIONS OFF)
  chassis_enable_warnings(test_can_frame)
  add_test(NAME chassis_can_frame_test COMMAND test_can_frame)
endif()

# On a host without ROS 2, configure and test the standalone protocol target.
find_package(ament_cmake QUIET)
if(NOT ament_cmake_FOUND)
  message(STATUS "ament_cmake not found: building only the ROS-independent targets and tests")
  return()
endif()

find_package(std_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rosidl_default_generators REQUIRED)

rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/McuChassisCommand.msg"
  "msg/ChassisFeedback.msg"
  DEPENDENCIES std_msgs
)

add_executable(command_input_node src/command_input_node.cpp)
ament_target_dependencies(command_input_node rclcpp std_msgs)
rosidl_get_typesupport_target(cpp_typesupport_target ${PROJECT_NAME} "rosidl_typesupport_cpp")
target_link_libraries(command_input_node PRIVATE
  chassis_protocol
  "${cpp_typesupport_target}"
)
target_compile_features(command_input_node PRIVATE cxx_std_17)
chassis_enable_warnings(command_input_node)

add_executable(chassis_interface_node src/chassis_interface_node.cpp)
ament_target_dependencies(chassis_interface_node rclcpp std_msgs)
target_link_libraries(chassis_interface_node PRIVATE "${cpp_typesupport_target}")
target_compile_features(chassis_interface_node PRIVATE cxx_std_17)
chassis_enable_warnings(chassis_interface_node)

add_executable(can_bridge_node src/can_bridge_node.cpp)
ament_target_dependencies(can_bridge_node rclcpp std_msgs)
target_link_libraries(can_bridge_node PRIVATE
  chassis_can_frame
  "${cpp_typesupport_target}"
)
target_compile_features(can_bridge_node PRIVATE cxx_std_17)
chassis_enable_warnings(can_bridge_node)

install(TARGETS command_input_node chassis_interface_node can_bridge_node
  DESTINATION lib/${PROJECT_NAME}
)

install(DIRECTORY config/
  DESTINATION share/${PROJECT_NAME}/config
)

install(DIRECTORY launch/
  DESTINATION share/${PROJECT_NAME}/launch
)

ament_export_dependencies(rosidl_default_runtime)
ament_package()
