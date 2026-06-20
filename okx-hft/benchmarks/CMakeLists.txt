add_executable(bench_ring_buffer bench_ring_buffer.cpp)
target_link_libraries(bench_ring_buffer PRIVATE okx_common benchmark::benchmark)
target_compile_options(bench_ring_buffer PRIVATE ${OKX_PROD_FLAGS})
