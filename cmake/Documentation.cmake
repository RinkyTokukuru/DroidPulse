include("${PROJECT_SOURCE_DIR}/dev-notes/Documentation.cmake" OPTIONAL)

add_custom_target(docs
    COMMAND "${CMAKE_COMMAND}" "-DDROIDPULSE_VERSION=${PROJECT_VERSION}"
            ${local_docs_option} -P "${PROJECT_SOURCE_DIR}/docs/doxygen/generate.cmake"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    COMMENT "Generating DroidPulse API documentation"
    VERBATIM)
