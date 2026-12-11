if(EXISTS "${SRC_DIR}/index.html")
    file(REMOVE_RECURSE "${DST_DIR}")
    file(COPY "${SRC_DIR}" DESTINATION "${DST_DIR}/..")
endif()
