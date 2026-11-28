# Building for this PC with Zig (for GZDoom's helper tools, which run during the build).
set(CMAKE_C_COMPILER "${CMAKE_CURRENT_LIST_DIR}/ncc.cmd")
set(CMAKE_CXX_COMPILER "${CMAKE_CURRENT_LIST_DIR}/ncxx.cmd")
set(CMAKE_AR "${CMAKE_CURRENT_LIST_DIR}/nar.cmd")
set(CMAKE_RANLIB "${CMAKE_CURRENT_LIST_DIR}/nranlib.cmd")
