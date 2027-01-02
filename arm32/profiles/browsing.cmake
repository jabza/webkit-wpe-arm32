# For a browser: the compiler knows from visits to real pages which code runs often. Pass it with -C after the chip's file.
# Needs clang 20 or later, and loses most of its effect with another version than the one it was recorded with.
# arm32/docs/BROWSING.md tells what was visited, what it brings, and how to record it again.
set(browsing "${CMAKE_BINARY_DIR}/browsing")
file(ARCHIVE_EXTRACT INPUT "${CMAKE_CURRENT_LIST_DIR}/browsing.tar.xz" DESTINATION "${browsing}")
set(USE_PGO_PROFILE ON CACHE BOOL "Use what a recording build counted")
set(PGO_PROFILE_PATH "${browsing}/browsing.profdata" CACHE FILEPATH "What the recording build counted")
