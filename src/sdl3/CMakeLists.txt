add_library(doonlunacy-sdl3-video STATIC IndexedVideo.cpp)
target_link_libraries(doonlunacy-sdl3-video PUBLIC SDL3pp::SDL3pp ${LIBEASTWOOD_LIBRARIES})

add_executable(doonlunacy-sdl3-preview Preview.cpp)
target_link_libraries(doonlunacy-sdl3-preview PRIVATE doonlunacy-sdl3-video)

if(BUILD_TESTING)
  add_executable(doonlunacy-sdl3-video-test ${DOONLUNACY_SOURCE_DIR}/test/sdl3_video_test.cpp)
  target_include_directories(doonlunacy-sdl3-video-test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR} ${DOONLUNACY_SOURCE_DIR}/include)
  target_link_libraries(doonlunacy-sdl3-video-test PRIVATE doonlunacy-sdl3-video)
  add_test(NAME sdl3-indexed-video COMMAND doonlunacy-sdl3-video-test)
  set_tests_properties(sdl3-indexed-video PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")
endif()
