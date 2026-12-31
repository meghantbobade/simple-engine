get_filename_component(SE_WORKSPACE "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(RAYLIB_INCLUDE_DIRS "${SE_WORKSPACE}/.deps/raylib/raylib-5.5_win64_mingw-w64/include")
set(RAYLIB_LIBRARIES "${SE_WORKSPACE}/.deps/raylib/raylib-5.5_win64_mingw-w64/lib/libraylib.a")
set(raylib_FOUND TRUE)
