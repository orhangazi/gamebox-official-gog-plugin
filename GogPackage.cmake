function(gog_package package helper)
    set(src "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    add_executable(GogStorePlugin "${src}/main.cpp")
    target_link_libraries(GogStorePlugin PRIVATE Qt6::Core Qt6::Network)
    target_compile_features(GogStorePlugin PRIVATE cxx_std_17)
    set_target_properties(GogStorePlugin PROPERTIES OUTPUT_NAME plugin RUNTIME_OUTPUT_DIRECTORY "${package}")
    add_custom_target(GogPackage ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${package}/dependencies"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${helper}" "${package}/dependencies/gogdl.exe"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${src}/manifest.json" "${package}/manifest.json"
        DEPENDS GogStorePlugin VERBATIM)
endfunction()

function(gog_distribution package destination)
    set(src "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(files ${gog_files} "${src}/NOTICE.md" )
    add_custom_command(TARGET GogPackage POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files} "${package}/dependencies" VERBATIM)
    install(TARGETS GogStorePlugin RUNTIME DESTINATION "${destination}")
    install(FILES "${src}/manifest.json" DESTINATION "${destination}")
    install(FILES ${files} DESTINATION "${destination}/dependencies")
endfunction()
