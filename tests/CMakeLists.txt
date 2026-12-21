function(hsmatch_add_test name)
  add_executable(${name} ${ARGN})
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(${name} PRIVATE hsmatch::core)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

hsmatch_add_test(smoke_test smoke_test.cpp)
hsmatch_add_test(types_test types_test.cpp)
