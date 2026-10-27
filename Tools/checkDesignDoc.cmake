# Docs freshness gate (CTest: DesignDocsFresh). Regenerates the
# design-system guide with the built DesignSystemGuide tool and compares it
# against the checked-in page. A failure means Source/DesignTokens.h or the
# generator changed without updating docs/design/design-system.html.
#
# Fix locally with:
#   cmake --build Build --target DesignSystemGuide
#   ./Build/DesignSystemGuide docs/design/design-system.html

if(NOT DEFINED GUIDE OR NOT DEFINED DOC OR NOT DEFINED BUILD_DIR)
  message(FATAL_ERROR "checkDesignDoc.cmake needs -DGUIDE= -DDOC= -DBUILD_DIR=")
endif()

set(fresh ${BUILD_DIR}/design-system-fresh.html)

execute_process(COMMAND ${GUIDE} ${fresh}
                RESULT_VARIABLE generate_result
                OUTPUT_VARIABLE generate_output
                ERROR_VARIABLE merge_output)
if(NOT generate_result EQUAL 0)
  message(FATAL_ERROR "DesignSystemGuide failed (${generate_result}): ${generate_output}${merge_output}")
endif()

execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${fresh} ${DOC}
                RESULT_VARIABLE compare_result
                OUTPUT_QUIET)
if(NOT compare_result EQUAL 0)
  message(FATAL_ERROR
    "${DOC} is stale. Regenerate with:\n"
    "  cmake --build Build --target DesignSystemGuide && ./Build/DesignSystemGuide docs/design/design-system.html")
endif()
