# 벤치마크 (AFFERORYTA_BUILD_BENCHMARKS=ON). Release 로 실행해야 의미가 있다: build\...\bin\Release\afferoryta_bench
add_executable(afferoryta_bench InputBenchmarks.cpp)
target_link_libraries(afferoryta_bench PRIVATE Afferoryta::Afferoryta afferoryta_warnings)
if(MSVC)
    target_compile_options(afferoryta_bench PRIVATE /utf-8)
endif()
