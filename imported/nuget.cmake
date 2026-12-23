function(fetch_nuget_package)
    set(options)
    set(oneValueArgs PACKAGE VERSION)
    set(multiValueArgs)
    cmake_parse_arguments(FETCH_NUGET_PACKAGE  "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT DEFINED FETCH_NUGET_PACKAGE_PACKAGE)
        message(FATAL_ERROR "Missing PACKAGE argument")
    endif()
    if (NOT DEFINED FETCH_NUGET_PACKAGE_VERSION)
        message(FATAL_ERROR "Missing VERSION argument")
    endif()

    set(DOWNLOAD_URL "https://www.nuget.org/api/v2/package/${FETCH_NUGET_PACKAGE_PACKAGE}/${FETCH_NUGET_PACKAGE_VERSION}")
    set(DOWNLOAD_FILE ${CMAKE_CURRENT_BINARY_DIR}/nuget/${FETCH_NUGET_PACKAGE_PACKAGE}-${FETCH_NUGET_PACKAGE_VERSION}.zip)
    set(PACKAGE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/nuget/${FETCH_NUGET_PACKAGE_PACKAGE}-${FETCH_NUGET_PACKAGE_VERSION})

    if (NOT EXISTS ${DOWNLOAD_FILE})
        message(STATUS "Downloading NuGet package \"${FETCH_NUGET_PACKAGE_PACKAGE}\" from \"${DOWNLOAD_URL}\".")

        file(DOWNLOAD "${DOWNLOAD_URL}" ${DOWNLOAD_FILE} STATUS DOWNLOAD_RESULT)

        list(GET DOWNLOAD_RESULT 0 DOWNLOAD_RESULT_CODE)
        if(NOT DOWNLOAD_RESULT_CODE EQUAL 0)
            message(FATAL_ERROR "Failed to download NuGet package \"${FETCH_NUGET_PACKAGE_PACKAGE}\" from \"${DOWNLOAD_URL}\". Error: ${DOWNLOAD_RESULT}.")
        endif()
    endif()

    file(ARCHIVE_EXTRACT
         INPUT ${DOWNLOAD_FILE}
         DESTINATION ${PACKAGE_DIRECTORY})

    message(STATUS "Adding NuGet package \"${FETCH_NUGET_PACKAGE_PACKAGE}\".")

    add_library(${FETCH_NUGET_PACKAGE_PACKAGE} INTERFACE)
    target_include_directories(${FETCH_NUGET_PACKAGE_PACKAGE} INTERFACE ${PACKAGE_DIRECTORY}/build/native/include)

    file(GLOB PACKAGE_BIN_FILES 
        ${PACKAGE_DIRECTORY}/build/native/bin/x64/*.exe
        ${PACKAGE_DIRECTORY}/build/native/bin/x64/*.dll
        ${PACKAGE_DIRECTORY}/build/native/bin/x64/*.pdb)

    foreach(PACKAGE_BIN_FILE ${PACKAGE_BIN_FILES})
        get_filename_component(PACKAGE_BIN_FILE_NAME ${PACKAGE_BIN_FILE} NAME)
        message("Generating custom command for ${PACKAGE_BIN_FILE_NAME}")
        add_custom_command(
            OUTPUT   ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>/${PACKAGE_BIN_FILE_NAME}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PACKAGE_BIN_FILE} ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>
            MAIN_DEPENDENCY  ${PACKAGE_BIN_FILE}
            COMMENT "Updating ${PACKAGE_BIN_FILE} into bin folder"
        )
        list(APPEND COPY_FILES ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>/${PACKAGE_BIN_FILE_NAME})
    endforeach()

    add_custom_target(${FETCH_NUGET_PACKAGE_PACKAGE}_copy DEPENDS "${COPY_FILES}")
    set_target_properties(${FETCH_NUGET_PACKAGE_PACKAGE}_copy PROPERTIES FOLDER CopyTargets)

    add_dependencies(${FETCH_NUGET_PACKAGE_PACKAGE} ${FETCH_NUGET_PACKAGE_PACKAGE}_copy)
    
endfunction(fetch_nuget_package)
