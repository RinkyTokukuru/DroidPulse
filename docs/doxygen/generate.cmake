cmake_minimum_required(VERSION 3.24)

find_program(DOXYGEN_EXECUTABLE NAMES doxygen REQUIRED)

get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(OUTPUT_DIR "${ROOT}/build/docs")
file(MAKE_DIRECTORY "${OUTPUT_DIR}")

# Preserve the installed version's tree, search and navigation scripts.
execute_process(
    COMMAND "${DOXYGEN_EXECUTABLE}" -w html "${OUTPUT_DIR}/default-header.html"
            "${OUTPUT_DIR}/default-footer.html" "${OUTPUT_DIR}/default.css"
    WORKING_DIRECTORY "${ROOT}"
    COMMAND_ERROR_IS_FATAL ANY)
file(READ "${OUTPUT_DIR}/default-header.html" header)
if(NOT header MATCHES "</head>")
    message(FATAL_ERROR "Unexpected Doxygen HTML template")
endif()
set(toggle [=[
<script src="$relpath^doxygen-awesome-darkmode-toggle.js"></script>
<script>
  DoxygenAwesomeDarkModeToggle.title = "Переключить светлую и тёмную тему";
  DoxygenAwesomeDarkModeToggle.init();
  document.addEventListener("DOMContentLoaded", () => {
    const toggle = document.querySelector("doxygen-awesome-dark-mode-toggle");
    if (!toggle) return;
    toggle.setAttribute("role", "button");
    toggle.setAttribute("aria-label", DoxygenAwesomeDarkModeToggle.title);
    toggle.tabIndex = 0;
    toggle.addEventListener("keydown", event => {
      if (event.key === "Enter" || event.key === " ") {
        event.preventDefault();
        toggle.click();
      }
    });
  });
</script>
]=])
# Standalone script placeholders can load optional libraries from a CDN.
string(REGEX REPLACE "\n[ \t]*[$][A-Za-z0-9_]+js[ \t]*\r?\n" "\n" header "${header}")
string(REPLACE "</head>" "${toggle}</head>" header "${header}")
file(WRITE "${OUTPUT_DIR}/header.html" "${header}")

if(DROIDPULSE_DOCS_EXTENSION)
    include("${DROIDPULSE_DOCS_EXTENSION}" OPTIONAL)
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/Doxyfile.in" "${OUTPUT_DIR}/Doxyfile" @ONLY)
execute_process(
    COMMAND "${DOXYGEN_EXECUTABLE}" "${OUTPUT_DIR}/Doxyfile"
    WORKING_DIRECTORY "${ROOT}"
    COMMAND_ERROR_IS_FATAL ANY)

# Doxygen 1.17 links to #index_~ but emits #index__7E for destructors.
# Its short alphabetical indexes can also omit the target anchors entirely.
file(GLOB indexes "${OUTPUT_DIR}/html/functions*.html" "${OUTPUT_DIR}/html/globals*.html"
                  "${OUTPUT_DIR}/html/namespacemembers*.html")
foreach(index IN LISTS indexes)
    file(READ "${index}" original)
    set(page "${original}")
    if(page MATCHES "id=\"index__7E\"" AND NOT page MATCHES "id=\"index_~\"")
        string(REPLACE "<a id=\"index__7E\"" "<a id=\"index_~\"></a><a id=\"index__7E\"" page "${page}")
    endif()
    string(REGEX MATCHALL "href=\"#index_[a-z]\"" letters "${page}")
    foreach(link IN LISTS letters)
        string(REGEX REPLACE ".*#index_([a-z]).*" "\\1" letter "${link}")
        string(TOUPPER "${letter}" upper)
        if(NOT page MATCHES "id=\"index_${letter}\"" AND page MATCHES "<li>[${upper}${letter}]")
            string(FIND "${page}" "${CMAKE_MATCH_0}" offset)
            string(SUBSTRING "${page}" 0 ${offset} before)
            string(SUBSTRING "${page}" ${offset} -1 rest)
            string(REGEX REPLACE "^<li>" "<li id=\"index_${letter}\">" rest "${rest}")
            set(page "${before}${rest}")
        endif()
    endforeach()
    if(NOT page STREQUAL original)
        file(WRITE "${index}" "${page}")
    endif()
endforeach()
message(STATUS "DroidPulse documentation: ${OUTPUT_DIR}/html/index.html")
