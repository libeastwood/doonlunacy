INCLUDE_DIRECTORIES(${DOONLUNACY_SOURCE_DIR}/include)

FIND_PACKAGE(Threads REQUIRED)
SET_SOURCE_FILES_PROPERTIES(sdl3/SoundPlayer.cpp sdl3/MusicTrack.cpp PROPERTIES COMPILE_DEFINITIONS SDL3PP_ENABLE_MIXER)

SET( DOONLUNACY_BASE_SRCS
  Application.cpp
  LiveGraphics.cpp
  misc/godot_battle.cpp
  Settings.cpp
  FontManager.cpp
  
  DataCache.cpp
  Gfx.cpp
  Sfx.cpp
  GameData.cpp
  houses.cpp		# just for colors, hope there will be a better place for these (otpetrik)
  Strings.cpp
  Log.cpp
  ResMan.cpp
  sdl3/SoundPlayer.cpp
  sdl3/MusicTrack.cpp
  TerrainClass.cpp
  MapClass.cpp
  gui2/MapWidget.cpp
  gui2/CockpitView.cpp
  MentatSilhouette.cpp
  CockpitGeometry.cpp
  MapGenerator.cpp
  mmath.cpp
  PlayerClass.cpp
  PythonObjects.cpp
  #structures/BarracksClass.cpp
  #structures/ConstructionYardClass.cpp
  #structures/GunTurretClass.cpp
  #structures/HeavyFactoryClass.cpp
  #structures/HighTechFactoryClass.cpp
  #structures/IXClass.cpp
  #structures/LightFactoryClass.cpp
  #structures/PalaceClass.cpp
  #structures/RadarClass.cpp
  #structures/RefineryClass.cpp
  #structures/RepairYardClass.cpp
  #structures/RocketTurretClass.cpp
  #structures/SiloClass.cpp
  #structures/StarPortClass.cpp
  #structures/WallClass.cpp
  #structures/SiloClass.cpp
  #structures/ConstructionYardClass.cpp
  objects/BuilderClass.cpp
  objects/AirUnit.cpp
  objects/Harvester.cpp
  objects/CitySandworm.cpp
  objects/GroundUnit.cpp
  objects/InfantryClass.cpp
  objects/ObjectClass.cpp
  objects/StructureClass.cpp
  objects/RefineryClass.cpp
  objects/UnitClass.cpp
  objects/WeaponClass.cpp
  Campaign.cpp
  MatchSession.cpp
  SplitMice.cpp
  MatchOrders.cpp
  CityGame.cpp
  QuantBotStrategy.cpp
  CityForces.cpp
  FormationPlanner.cpp
  CampaignRegions.cpp
  CampaignCheckpoint.cpp
  GameMan.cpp
  #ObjectTree.cpp
  #ObjectPointer.cpp
)

SET( DOONLUNACY_STATE_SRCS
  states/CampaignRegionMenu.cpp
  states/Editor.cpp
  states/HouseChoiceMenu.cpp
  states/HouseChoiceInfoMenu.cpp
  states/CutSceneState2.cpp
  states/GameMenu.cpp
  states/MenuBase.cpp
  states/MainMenu.cpp
  states/Multiplayer.cpp
  states/MainMenuBase.cpp
  states/MentatMenu.cpp
  states/MentatInfoMenu.cpp
  states/OptionsMenu.cpp
  states/SingleMenu.cpp
  states/SkirmishGame.cpp
  states/SkirmishMenu.cpp
  states/State.cpp
  states/TopLevelState.cpp
)

SET( DOONLUNACY_GUI_SRCS
  gui2/Widget.cpp
  gui2/Container.cpp
  gui2/Button.cpp
  gui2/VBox.cpp
  gui2/Label.cpp
  gui2/Frame.cpp
  gui2/HScale.cpp
  gui2/Counter.cpp
  gui2/SelectionBox.cpp
)

SET( GAMEDATAUTIL_SRCS
  misc/gamedatautil.cpp
  gui2/Widget.cpp
  gui2/Container.cpp
  gui2/Label.cpp
  states/State.cpp
  states/TopLevelState.cpp
  ${DOONLUNACY_BASE_SRCS}
)

# MapSeed moved out of the LGPL core. Older installations export it directly.
find_library(DOON_DUNEMAP NAMES eastwood-dunemap HINTS ${LIBEASTWOOD_LIBRARY_DIRS})
if(DOON_DUNEMAP)
  list(APPEND LIBEASTWOOD_LIBRARIES "${DOON_DUNEMAP}")
endif()

SET(DOONLUNACY_LIBRARIES
  doon-enet
  ${LIBEASTWOOD_LIBRARIES}
  Boost::filesystem
  Boost::python${Python3_VERSION_MAJOR}${Python3_VERSION_MINOR}
  Python3::Python
  doonlunacy-sdl3-video
  SDL3_mixer::SDL3_mixer
  Threads::Threads
)

set(mentat_meshes "${CMAKE_CURRENT_BINARY_DIR}/MentatMeshes.inc")
add_custom_command(OUTPUT "${mentat_meshes}"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/mentat_models.py" --header "${mentat_meshes}"
  DEPENDS "${CMAKE_SOURCE_DIR}/tools/mentat_models.py" "${CMAKE_SOURCE_DIR}/tools/sprite_footprints.json" VERBATIM)
set_source_files_properties(gui2/CockpitView.cpp PROPERTIES OBJECT_DEPENDS "${mentat_meshes}"
  INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}")

ADD_LIBRARY(doonlunacy-game-objects OBJECT ${DOONLUNACY_BASE_SRCS} ${DOONLUNACY_STATE_SRCS} ${DOONLUNACY_GUI_SRCS})
TARGET_LINK_LIBRARIES(doonlunacy-game-objects PUBLIC ${DOONLUNACY_LIBRARIES})
TARGET_COMPILE_DEFINITIONS(doonlunacy-game-objects PRIVATE RELATIVE_GAME_DIR="${DOONLUNACY_RELATIVE_GAME_DATA_DIR}")

ADD_EXECUTABLE(doonlunacy main.cpp)
TARGET_LINK_LIBRARIES(doonlunacy PRIVATE doonlunacy-game-objects)
IF(EMSCRIPTEN)
  SET_TARGET_PROPERTIES(doonlunacy PROPERTIES SUFFIX ".js")
  TARGET_LINK_OPTIONS(doonlunacy PRIVATE
    "-pthread" "-fexceptions" "-sUSE_ZLIB=1"
    "-sPTHREAD_POOL_SIZE=4" "-sALLOW_MEMORY_GROWTH=1"
    "-sINITIAL_MEMORY=128MB" "-sMAXIMUM_MEMORY=1GB" "-sSTACK_SIZE=4MB"
    "-sMODULARIZE=1" "-sEXPORT_NAME=createDoonLunacy"
    "-sEXPORTED_RUNTIME_METHODS=FS,callMain" "-sFORCE_FILESYSTEM=1" "-lidbfs.js"
    "SHELL:--preload-file \"${DOONLUNACY_WASM_SDK}/lib/python3.13@/usr/local/lib/python3.13\""
    "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/python@/usr/local/share/games/doonlunacy/python\""
    "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/city@/usr/local/share/games/doonlunacy/city\"")
ENDIF()
INSTALL(TARGETS doonlunacy DESTINATION ${CMAKE_INSTALL_BINDIR})
IF(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  INSTALL(FILES ${CMAKE_SOURCE_DIR}/godot/project.godot ${CMAKE_SOURCE_DIR}/godot/live_view.gd ${CMAKE_SOURCE_DIR}/godot/live_catalog.gd
    DESTINATION ${DOONLUNACY_GAME_DATA_DIR}/godot)
  INSTALL(DIRECTORY ${CMAKE_SOURCE_DIR}/godot/models DESTINATION ${DOONLUNACY_GAME_DATA_DIR}/godot
    FILES_MATCHING PATTERN "*.glb")
ENDIF()

IF(BUILD_TESTING)
  ADD_EXECUTABLE(doonlunacy-music-test sdl3/MusicTrack.cpp ${DOONLUNACY_SOURCE_DIR}/test/music_test.cpp)
  TARGET_INCLUDE_DIRECTORIES(doonlunacy-music-test PRIVATE sdl3)
  TARGET_COMPILE_DEFINITIONS(doonlunacy-music-test PRIVATE SDL3PP_ENABLE_MIXER)
  TARGET_LINK_LIBRARIES(doonlunacy-music-test PRIVATE ${LIBEASTWOOD_LIBRARIES}
    SDL3pp::SDL3pp SDL3_mixer::SDL3_mixer Threads::Threads)
  ADD_TEST(NAME music-stream COMMAND ${Python3_EXECUTABLE}
    ${DOONLUNACY_SOURCE_DIR}/test/run_music.py $<TARGET_FILE:doonlunacy-music-test>)
  SET_TESTS_PROPERTIES(music-stream PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy" TIMEOUT 20)
  INCLUDE(${DOONLUNACY_SOURCE_DIR}/cmake/AssetFreeTests.cmake)
  ADD_EXECUTABLE(doonlunacy-view-test LiveGraphics.cpp ${DOONLUNACY_SOURCE_DIR}/test/live_graphics_test.cpp)
  TARGET_LINK_LIBRARIES(doonlunacy-view-test PRIVATE SDL3pp::SDL3pp)
  ADD_TEST(NAME live-graphics-fallback COMMAND doonlunacy-view-test)
  SET(DOONLUNACY_RETAIL_TEST_DATA "" CACHE PATH "Optional directory containing the retail Dune II PAK files for integration tests")
  # Compile the integration harnesses even when private data is unavailable.
  ADD_EXECUTABLE(doonlunacy-multiplayer-test ${DOONLUNACY_SOURCE_DIR}/test/retail_multiplayer_test.cpp)
  TARGET_LINK_LIBRARIES(doonlunacy-multiplayer-test PRIVATE doonlunacy-game-objects)
  ADD_EXECUTABLE(doonlunacy-retail-test ${DOONLUNACY_SOURCE_DIR}/test/retail_campaign_test.cpp)
  TARGET_LINK_LIBRARIES(doonlunacy-retail-test PRIVATE doonlunacy-game-objects)
  IF(DOONLUNACY_RETAIL_TEST_DATA)
    ADD_TEST(NAME retail-music COMMAND ${Python3_EXECUTABLE}
      ${DOONLUNACY_SOURCE_DIR}/test/run_music.py $<TARGET_FILE:doonlunacy-music-test>
      "${DOONLUNACY_RETAIL_TEST_DATA}")
    SET_TESTS_PROPERTIES(retail-music PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy" TIMEOUT 30)
    FOREACH(mode coop duel duel-swapped coop-timeout)
      ADD_TEST(NAME multiplayer-${mode} COMMAND ${Python3_EXECUTABLE}
        ${DOONLUNACY_SOURCE_DIR}/test/run_multiplayer.py
        $<TARGET_FILE:doonlunacy-multiplayer-test> "${DOONLUNACY_RETAIL_TEST_DATA}" ${mode})
      # Port discovery + mismatch + replay + optional disconnect grace period.
      SET_TESTS_PROPERTIES(multiplayer-${mode} PROPERTIES TIMEOUT 330)
    ENDFOREACH()
    ADD_TEST(NAME split-screen COMMAND ${Python3_EXECUTABLE}
      ${DOONLUNACY_SOURCE_DIR}/test/run_retail_campaign.py
      $<TARGET_FILE:doonlunacy-multiplayer-test> "${DOONLUNACY_RETAIL_TEST_DATA}" split)
    ADD_TEST(NAME split-screen-swapped COMMAND ${Python3_EXECUTABLE}
      ${DOONLUNACY_SOURCE_DIR}/test/run_retail_campaign.py
      $<TARGET_FILE:doonlunacy-multiplayer-test> "${DOONLUNACY_RETAIL_TEST_DATA}" split-swapped)
    ADD_TEST(NAME retail-campaign COMMAND ${Python3_EXECUTABLE}
      ${DOONLUNACY_SOURCE_DIR}/test/run_retail_campaign.py
      $<TARGET_FILE:doonlunacy-retail-test> "${DOONLUNACY_RETAIL_TEST_DATA}")
    ADD_TEST(NAME retail-cockpit COMMAND ${Python3_EXECUTABLE}
      ${DOONLUNACY_SOURCE_DIR}/test/run_retail_campaign.py
      $<TARGET_FILE:doonlunacy-retail-test> "${DOONLUNACY_RETAIL_TEST_DATA}" cockpit)
    ADD_TEST(NAME retail-city COMMAND ${Python3_EXECUTABLE}
      ${DOONLUNACY_SOURCE_DIR}/test/run_retail_campaign.py
      $<TARGET_FILE:doonlunacy-retail-test> "${DOONLUNACY_RETAIL_TEST_DATA}" city)
  ENDIF()
  ADD_TEST(NAME city-rules COMMAND ${CMAKE_COMMAND} -E env
    "PYTHONPATH=${DOONLUNACY_SOURCE_DIR}/python" PYTHONDONTWRITEBYTECODE=1
    ${Python3_EXECUTABLE} ${DOONLUNACY_SOURCE_DIR}/test/city_test.py)
  ADD_TEST(NAME geometry-orbit COMMAND ${CMAKE_COMMAND} -E env
    "PYTHONPATH=${DOONLUNACY_SOURCE_DIR}/tools" PYTHONDONTWRITEBYTECODE=1
    ${Python3_EXECUTABLE} ${DOONLUNACY_SOURCE_DIR}/test/geometry_orbit_test.py)
  FIND_PROGRAM(DOONLUNACY_GODOT_EXECUTABLE NAMES godot4 godot)
  IF(DOONLUNACY_GODOT_EXECUTABLE)
    IF(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      ADD_TEST(NAME godot-live-view COMMAND doonlunacy-view-test --godot "${DOONLUNACY_GODOT_EXECUTABLE}")
      IF(DOONLUNACY_RETAIL_TEST_DATA)
        SET_TESTS_PROPERTIES(multiplayer-coop multiplayer-coop-timeout multiplayer-duel
          multiplayer-duel-swapped PROPERTIES ENVIRONMENT
          "DOON_GODOT=${DOONLUNACY_GODOT_EXECUTABLE};DOON_REQUIRE_VIEW=1")
        ADD_TEST(NAME live-graphics-determinism COMMAND ${Python3_EXECUTABLE}
          ${DOONLUNACY_SOURCE_DIR}/test/compare_switch.py
          $<TARGET_FILE:doonlunacy-retail-test> "${DOONLUNACY_RETAIL_TEST_DATA}")
        # Avoid competing headless renderers during time-sensitive lockstep tests.
        SET_TESTS_PROPERTIES(multiplayer-coop multiplayer-coop-timeout multiplayer-duel
          multiplayer-duel-swapped split-screen split-screen-swapped godot-live-view
          live-graphics-determinism PROPERTIES RESOURCE_LOCK live_renderer)
        SET_TESTS_PROPERTIES(live-graphics-determinism PROPERTIES TIMEOUT 1250 ENVIRONMENT
          "DOON_GODOT=${DOONLUNACY_GODOT_EXECUTABLE};DOON_REQUIRE_VIEW=1")
      ENDIF()
    ENDIF()
    IF(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      ADD_EXECUTABLE(doonlunacy-observer-test ../test/observer_mailbox_test.cpp)
      ADD_TEST(NAME godot-sdl-observer COMMAND ${Python3_EXECUTABLE}
        ${DOONLUNACY_SOURCE_DIR}/test/run_observer.py $<TARGET_FILE:doonlunacy-observer-test>
        "${DOONLUNACY_GODOT_EXECUTABLE}" ${DOONLUNACY_SOURCE_DIR}/godot)
      SET_TESTS_PROPERTIES(godot-sdl-observer PROPERTIES TIMEOUT 40
        FAIL_REGULAR_EXPRESSION "SCRIPT ERROR:|ERROR:")
    ENDIF()
    ADD_TEST(NAME godot-battle-terrain COMMAND ${DOONLUNACY_GODOT_EXECUTABLE}
      --headless --path ${DOONLUNACY_SOURCE_DIR}/godot --script res://tests/battle_terrain_test.gd)
    SET_TESTS_PROPERTIES(godot-battle-terrain PROPERTIES TIMEOUT 45
      FAIL_REGULAR_EXPRESSION "SCRIPT ERROR:|ERROR:" PASS_REGULAR_EXPRESSION "Battle terrain: [0-9]+ checks, 0 failures")
    ADD_TEST(NAME godot-field-headless COMMAND ${DOONLUNACY_GODOT_EXECUTABLE}
      --headless --path ${DOONLUNACY_SOURCE_DIR}/godot --script res://tests/field_test.gd)
  ENDIF()
  ADD_EXECUTABLE(doonlunacy-campaign-test Campaign.cpp ${DOONLUNACY_SOURCE_DIR}/test/campaign_test.cpp)
  ADD_EXECUTABLE(doonlunacy-formation-test FormationPlanner.cpp ${DOONLUNACY_SOURCE_DIR}/test/formation_test.cpp)
  ADD_TEST(NAME formations COMMAND doonlunacy-formation-test)
  ADD_EXECUTABLE(doonlunacy-city-forces-test CityForces.cpp QuantBotStrategy.cpp ${DOONLUNACY_SOURCE_DIR}/test/city_forces_test.cpp)
  ADD_TEST(NAME city-forces COMMAND doonlunacy-city-forces-test)
  ADD_TEST(NAME campaign-rules COMMAND doonlunacy-campaign-test)
  ADD_EXECUTABLE(doonlunacy-map-seed-test ${DOONLUNACY_SOURCE_DIR}/test/map_seed_test.cpp)
  TARGET_LINK_LIBRARIES(doonlunacy-map-seed-test PRIVATE ${LIBEASTWOOD_LIBRARIES} Threads::Threads)
  ADD_TEST(NAME map-seed COMMAND doonlunacy-map-seed-test)
ENDIF()

IF(BUILD_UTIL)
  ADD_EXECUTABLE(gamedatautil ${GAMEDATAUTIL_SRCS})
  TARGET_LINK_LIBRARIES(gamedatautil ${DOONLUNACY_LIBRARIES})
  TARGET_COMPILE_DEFINITIONS(gamedatautil PRIVATE
    RELATIVE_GAME_DIR="${DOONLUNACY_UTIL_RELATIVE_GAME_DATA_DIR}")
  INSTALL(TARGETS gamedatautil DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/doonlunacy)
ENDIF()

# Optional offline authoring utility. Runtime models have no WSA dependency.
add_executable(mentat-frames EXCLUDE_FROM_ALL ../tools/mentat_frames.cpp)
target_link_libraries(mentat-frames PRIVATE ${LIBEASTWOOD_LIBRARIES})

add_executable(doonlunacy-godot-battle misc/godot_main.cpp)
target_link_libraries(doonlunacy-godot-battle PRIVATE doonlunacy-game-objects)
install(TARGETS doonlunacy-godot-battle DESTINATION ${CMAKE_INSTALL_BINDIR})

include(CheckCXXSourceCompiles)
include(CMakePushCheckState)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_INCLUDES ${LIBEASTWOOD_INCLUDE_DIRS})
check_cxx_source_compiles("#include <eastwood/Surface.h>
int main(){ return eastwood::Mmpx2X == eastwood::SuperXbr2X; }" HAVE_EASTWOOD_ART_SCALERS)
cmake_pop_check_state()
if(HAVE_EASTWOOD_ART_SCALERS)
  set_property(SOURCE gui2/CockpitView.cpp APPEND PROPERTY COMPILE_DEFINITIONS HAVE_EASTWOOD_ART_SCALERS)
  target_compile_definitions(mentat-frames PRIVATE HAVE_EASTWOOD_ART_SCALERS)
  set_property(SOURCE misc/godot_battle.cpp APPEND PROPERTY COMPILE_DEFINITIONS HAVE_EASTWOOD_ART_SCALERS)
endif()
