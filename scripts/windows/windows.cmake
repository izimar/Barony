# Keep MSVC adjustments local to the CMake game target. CMake supplies quoting.
function(configure_windows_game)
  if(NOT MSVC OR NOT TARGET barony)
    message(FATAL_ERROR "This profile requires the Barony MSVC game target")
  endif()
  get_target_property(libs barony LINK_LIBRARIES)
  list(REMOVE_ITEM libs "-lm" "-lc")
  set_property(TARGET barony PROPERTY LINK_LIBRARIES "${libs}")
  target_compile_features(barony PRIVATE cxx_std_17)
  target_compile_definitions(barony PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(barony PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:/bigobj>"
    "$<$<COMPILE_LANGUAGE:CXX>:/FI${CMAKE_CURRENT_FUNCTION_LIST_DIR}/compat.hpp>")
  target_include_directories(barony PRIVATE "${BARONY_WIN32_LIBRARIES}/include")
  target_link_libraries(barony "${BARONY_WIN32_LIBRARIES}/lib/glew32.lib" opengl32)
endfunction()
cmake_language(DEFER CALL configure_windows_game)
