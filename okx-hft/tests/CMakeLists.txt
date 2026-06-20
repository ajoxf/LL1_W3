# Unit tests keep exceptions/RTTI enabled (GoogleTest needs them).
add_executable(okx_tests
  test_ring_buffer.cpp
  test_memory_pool.cpp
  test_time_utils.cpp
  test_fixed_point.cpp
)
target_link_libraries(okx_tests PRIVATE okx_common GTest::gtest_main)
target_compile_options(okx_tests PRIVATE ${OKX_PROD_FLAGS} ${OKX_SAN_FLAGS})
target_link_options(okx_tests PRIVATE ${OKX_SAN_FLAGS})

include(GoogleTest)
gtest_discover_tests(okx_tests)
