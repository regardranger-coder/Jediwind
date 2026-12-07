openmw_add_executable(jediwind-inspect
    main.cpp
)

target_link_libraries(jediwind-inspect
    components
)

if (WIN32)
    target_sources(jediwind-inspect PRIVATE ${CMAKE_SOURCE_DIR}/files/windows/other-apps.manifest)
    install(TARGETS jediwind-inspect RUNTIME DESTINATION ".")
endif()

if (MSVC AND PRECOMPILE_HEADERS_WITH_MSVC)
    target_precompile_headers(jediwind-inspect REUSE_FROM components)
endif()
