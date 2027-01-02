ADD_EXECUTABLE(doonlunacy-match-session-test ${DOONLUNACY_SOURCE_DIR}/src/MatchSession.cpp ${DOONLUNACY_SOURCE_DIR}/test/match_session_test.cpp)
TARGET_INCLUDE_DIRECTORIES(doonlunacy-match-session-test PRIVATE ${DOONLUNACY_SOURCE_DIR}/include)
TARGET_LINK_LIBRARIES(doonlunacy-match-session-test PRIVATE doon-enet)
ADD_TEST(NAME renderer-switch-vectors COMMAND ${Python3_EXECUTABLE}
  ${DOONLUNACY_SOURCE_DIR}/test/renderer_switch_vectors.py)
ADD_TEST(NAME multiplayer-harness COMMAND ${Python3_EXECUTABLE}
  ${DOONLUNACY_SOURCE_DIR}/test/test_multiplayer_harness.py)
SET_TESTS_PROPERTIES(multiplayer-harness PROPERTIES TIMEOUT 60)
ADD_TEST(NAME network-lockstep COMMAND doonlunacy-match-session-test)
ADD_TEST(NAME switch-trace-reader COMMAND ${Python3_EXECUTABLE} -B
  ${DOONLUNACY_SOURCE_DIR}/test/test_switch_trace.py)
ADD_TEST(NAME live-model-catalog COMMAND ${Python3_EXECUTABLE} -B
  ${DOONLUNACY_SOURCE_DIR}/test/test_live_catalog.py)

ADD_EXECUTABLE(doonlunacy-battle-order-codec-test ${DOONLUNACY_SOURCE_DIR}/test/battle_order_codec_test.cpp)
TARGET_INCLUDE_DIRECTORIES(doonlunacy-battle-order-codec-test PRIVATE ${DOONLUNACY_SOURCE_DIR}/include)
ADD_TEST(NAME battle-order-codec COMMAND doonlunacy-battle-order-codec-test)

ADD_EXECUTABLE(doonlunacy-application-frame-clock-test ${DOONLUNACY_SOURCE_DIR}/test/application_frame_clock_test.cpp)
TARGET_INCLUDE_DIRECTORIES(doonlunacy-application-frame-clock-test PRIVATE ${DOONLUNACY_SOURCE_DIR}/include)
ADD_TEST(NAME application-frame-clock COMMAND doonlunacy-application-frame-clock-test)
