function(droidpulse_add_translations target)
    set(catalogs
        "${PROJECT_SOURCE_DIR}/translations/droidpulse_ru.ts"
        "${PROJECT_SOURCE_DIR}/translations/droidpulse_en.ts")

    # Only an explicit refresh edits the source catalogs.
    add_custom_target(update_translations
        COMMAND Qt6::lupdate app ui -extensions cpp,hpp,ui -I app -source-language ru
                -no-obsolete -locations none -ts ${catalogs}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        COMMENT "Updating DroidPulse translation sources"
        VERBATIM)

    # Embed Qt's standard dialog translations alongside the application catalogs.
    qt6_add_lrelease(TS_FILES ${catalogs}
        MERGE_QT_TRANSLATIONS QT_TRANSLATION_CATALOGS qtbase
        OPTIONS -fail-on-unfinished
        QM_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
        QM_FILES_OUTPUT_VARIABLE qm_files)
    qt_add_resources(${target} droidpulse_languages PREFIX "/i18n"
        BASE "${PROJECT_BINARY_DIR}" FILES ${qm_files})
endfunction()
