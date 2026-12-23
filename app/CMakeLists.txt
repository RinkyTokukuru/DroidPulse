# Each module keeps declarations in inc/ and implementations in src/.
function(droidpulse_sources target module)
    foreach(unit IN LISTS ARGN)
        target_sources(${target} PRIVATE ${module}/inc/${unit}.hpp ${module}/src/${unit}.cpp)
    endforeach()
endfunction()

set(ui_dir "${PROJECT_SOURCE_DIR}/ui")
set(resource_dir "${PROJECT_SOURCE_DIR}/resources")

add_library(lab STATIC)
droidpulse_sources(lab core paths formatting redaction process_runner localization)
target_sources(lab PRIVATE core/inc/log_levels.hpp core/inc/settings_keys.hpp)
droidpulse_sources(lab images android_image image_catalog)
droidpulse_sources(lab android android android_parsers adb emulator apk_analyzer app_manager monitor platform
    environment)
target_sources(lab PRIVATE android/inc/hardware_limits.hpp android/inc/packages.hpp android/inc/timeouts.hpp)
droidpulse_sources(lab profiles profile profile_manager profile_repository profile_validator)
droidpulse_sources(lab diagnostics log_panel log_entry log_model log_filter log_delegate log_table log_level_picker
    analyzer diagnostics_stream)
droidpulse_sources(lab history session_store session_environment database repository report_exporter)
target_sources(lab PRIVATE history/inc/mark_context.hpp)
droidpulse_sources(lab session session_controller)
droidpulse_sources(lab setup installer system_image_manager)
droidpulse_sources(lab updates releases updatearchive updatefiles updateprocess)
target_sources(lab PRIVATE updates/inc/update_limits.hpp)
droidpulse_add_translations(lab)
qt_add_ui(lab SOURCES
    "${ui_dir}/diagnostics/logpanel.ui"
    "${ui_dir}/diagnostics/loglevelpicker.ui")
qt_add_resources(lab lab_assets PREFIX "/" BASE "${resource_dir}" FILES
    "${resource_dir}/styles/logpanel.qss"
    "${resource_dir}/templates/report.html"
    "${resource_dir}/templates/report.css")
target_include_directories(lab PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(lab PUBLIC Qt6::Core Qt6::Widgets Qt6::Sql Qt6::Concurrent Qt6::Svg Qt6::Network)
if(MINGW)
    target_link_libraries(lab PRIVATE z)
else()
    target_link_libraries(lab PUBLIC ZLIB::ZLIB)
endif()

add_library(desktop STATIC)
droidpulse_sources(desktop setup setup system_images_dialog)
droidpulse_sources(desktop updates update_button install_dialog)
droidpulse_sources(desktop window window overview_page library_page history_page settings_page apk_details
    session_review screenshot_dialog appearance device_art metrics_plot environment_page profiles_page profile_labels)
target_sources(desktop PRIVATE window/inc/table_rows.hpp)
qt_add_ui(desktop SOURCES
    "${ui_dir}/setup/setup.ui"
    "${ui_dir}/setup/systemimages.ui"
    "${ui_dir}/updates/installdialog.ui"
    "${ui_dir}/window/apkdetails.ui"
    "${ui_dir}/window/mainwindow.ui"
    "${ui_dir}/window/environment.ui"
    "${ui_dir}/window/profiles.ui"
    "${ui_dir}/window/overview.ui"
    "${ui_dir}/window/library.ui"
    "${ui_dir}/window/history.ui"
    "${ui_dir}/window/sessionreview.ui"
    "${ui_dir}/window/screenshot_dialog.ui"
    "${ui_dir}/window/settings.ui")
qt_add_resources(desktop desktop_assets PREFIX "/" BASE "${resource_dir}" FILES
    "${resource_dir}/android-sdk-license.txt"
    "${resource_dir}/styles/theme.qss"
    "${resource_dir}/styles/dark.qss"
    "${resource_dir}/icons/camera.svg"
    "${resource_dir}/icons/chevron-down.svg"
    "${resource_dir}/icons/chevron-down-dark.svg"
    "${resource_dir}/icons/chevron-up.svg"
    "${resource_dir}/icons/chevron-up-dark.svg"
    "${resource_dir}/icons/history.svg"
    "${resource_dir}/icons/home.svg"
    "${resource_dir}/icons/library.svg"
    "${resource_dir}/icons/link.svg"
    "${resource_dir}/icons/list.svg"
    "${resource_dir}/icons/logo.svg"
    "${resource_dir}/icons/mark.svg"
    "${resource_dir}/icons/menu.svg"
    "${resource_dir}/icons/open.svg"
    "${resource_dir}/icons/package.svg"
    "${resource_dir}/icons/phone.svg"
    "${resource_dir}/icons/play.svg"
    "${resource_dir}/icons/refresh.svg"
    "${resource_dir}/icons/rotate.svg"
    "${resource_dir}/icons/save.svg"
    "${resource_dir}/icons/settings.svg"
    "${resource_dir}/icons/stop.svg")
target_link_libraries(desktop PUBLIC lab)

add_executable(DroidPulse WIN32 main.cpp)
target_compile_definitions(DroidPulse PRIVATE APKLAB_VERSION="${PROJECT_VERSION}")
file(GENERATE OUTPUT "${PROJECT_BINARY_DIR}/DroidPulse.version" CONTENT "${PROJECT_VERSION}\n")
if(WIN32)
    target_sources(DroidPulse PRIVATE "${resource_dir}/app.rc")
    target_compile_definitions(DroidPulse PRIVATE
        APP_MAJOR=${PROJECT_VERSION_MAJOR} APP_MINOR=${PROJECT_VERSION_MINOR} APP_PATCH=${PROJECT_VERSION_PATCH})
endif()
target_link_libraries(DroidPulse PRIVATE desktop)

# Recreate resources/app.ico on demand, using the same embedded logo as the application.
add_executable(make-icon EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/scripts/tools/make-icon.cpp")
target_link_libraries(make-icon PRIVATE desktop)
