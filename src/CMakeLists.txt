set(SOURCE_FILES
    collector.cpp
    exporter.cpp
    otlp.cpp
    )

add_library(${PROJECT_NAME} ${SOURCE_FILES})
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)
target_include_directories(${PROJECT_NAME} PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
# Only the sources need Asio, so users do not have to find it.
target_link_libraries(${PROJECT_NAME} PUBLIC Threads::Threads PRIVATE $<BUILD_INTERFACE:asio::asio>)
if (WIN32)
  target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32 mswsock)
endif()
if (MSVC)
  target_compile_options(${PROJECT_NAME} PRIVATE /bigobj)
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES EXPORT_NAME libmetriq)
install(TARGETS ${PROJECT_NAME} EXPORT libmetriqTargets
        PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

set(config_dir "${CMAKE_INSTALL_LIBDIR}/cmake/libmetriq")
install(EXPORT libmetriqTargets NAMESPACE libmetriq:: DESTINATION "${config_dir}")
install(FILES "${PROJECT_SOURCE_DIR}/cmake/libmetriqConfig.cmake" DESTINATION "${config_dir}")
