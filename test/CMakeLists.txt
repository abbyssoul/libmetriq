set(TEST_SOURCE_FILES
        main_gtest.cpp
        ci/teamcity_messages.cpp
        ci/teamcity_gtest.cpp
        test_collector.cpp
        test_exporter.cpp
        test_metrics.cpp
        test_otlp.cpp
    )

find_package(GTest REQUIRED)

add_executable(test_${PROJECT_NAME} EXCLUDE_FROM_ALL ${TEST_SOURCE_FILES})

target_link_libraries(test_${PROJECT_NAME}
    ${PROJECT_NAME}
    GTest::gtest
    asio::asio
    $<$<PLATFORM_ID:Linux>:rt>
    )

# Windows has no RPATH: put the library DLL next to the test so the loader finds it.
# A missing DLL raises a "DLL not found" system dialog, which blocks forever on a CI runner.
get_target_property(LIBRARY_TYPE ${PROJECT_NAME} TYPE)
if (WIN32 AND LIBRARY_TYPE STREQUAL "SHARED_LIBRARY")
  add_custom_command(TARGET test_${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:${PROJECT_NAME}> $<TARGET_FILE_DIR:test_${PROJECT_NAME}>)
endif()

# Some tests have to wait for time limits: `ctest -j` runs these parts at the same time.
set(TEST_PARTS 4)
math(EXPR LAST_PART "${TEST_PARTS} - 1")
foreach(PART RANGE ${LAST_PART})
  add_test(
      NAME test_${PROJECT_NAME}_${PART}
      COMMAND test_${PROJECT_NAME}
      )
  set_tests_properties(test_${PROJECT_NAME}_${PART} PROPERTIES
      ENVIRONMENT "GTEST_TOTAL_SHARDS=${TEST_PARTS};GTEST_SHARD_INDEX=${PART}")
endforeach()
