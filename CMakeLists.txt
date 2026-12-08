cmake_minimum_required(VERSION 3.10)
project(OblionCompiler CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(oblionc
  src/main.cpp src/lexer.cpp src/parser.cpp src/semantic.cpp src/sdd.cpp
  src/tac.cpp src/optimizer.cpp src/loopopt.cpp src/codegen.cpp src/vm.cpp
  src/grammar.cpp src/lr.cpp src/report1.cpp src/report2.cpp)

# copy the grammar next to the executable so the grammar analysis finds it
add_custom_command(TARGET oblionc POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:oblionc>/grammar
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/grammar/oblion.bnf $<TARGET_FILE_DIR:oblionc>/grammar/oblion.bnf)
