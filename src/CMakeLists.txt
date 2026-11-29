INCLUDE_DIRECTORIES(${DOONLUNACY_SOURCE_DIR}/include)

IF(DOONLUNACY_USE_SDL3PP)
  SET(DOONLUNACY_SOUND_SRC sdl3/SoundPlayer.cpp)
  SET(DOONLUNACY_SDL_LIBRARIES doonlunacy-sdl3-video SDL3_mixer::SDL3_mixer)
  ADD_COMPILE_DEFINITIONS(DOONLUNACY_USE_SDL3PP SDL3PP_ENABLE_MIXER)
ELSE()
  SET(DOONLUNACY_SOUND_SRC SoundPlayer.cpp)
  SET(DOONLUNACY_SDL_LIBRARIES ${SDLMIXER_LIBRARY} ${SDL_LIBRARY})
ENDIF()

SET( DOONLUNACY_BASE_SRCS
  Application.cpp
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
  ${DOONLUNACY_SOUND_SRC}
  TerrainClass.cpp
  MapClass.cpp
  gui2/MapWidget.cpp
  MapGenerator.cpp
  mmath.cpp
  MapSeed.cpp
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
  objects/GroundUnit.cpp
  objects/InfantryClass.cpp
  objects/ObjectClass.cpp
  objects/StructureClass.cpp
  objects/UnitClass.cpp
  objects/WeaponClass.cpp
  GameMan.cpp
  PriorityQ.cpp
  #ObjectTree.cpp
  #ObjectPointer.cpp
)

SET( DOONLUNACY_STATE_SRCS
  #CampaignMenu.cpp
  states/Editor.cpp
  states/HouseChoiceMenu.cpp
  states/HouseChoiceInfoMenu.cpp
  states/CutSceneState2.cpp
  states/GameMenu.cpp
  states/MenuBase.cpp
  states/MainMenu.cpp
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

SET( DOONLUNACY_SRCS
  main.cpp
  ${DOONLUNACY_BASE_SRCS}
  ${DOONLUNACY_STATE_SRCS}
  ${DOONLUNACY_GUI_SRCS}
)

SET( PAKVIEW_SRCS
  ${DOONLUNACY_BASE_SRCS}
  ${DOONLUNACY_GUI_SRCS}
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

ADD_EXECUTABLE(doonlunacy ${DOONLUNACY_SRCS})

SET(DOONLUNACY_LIBRARIES
  ${LIBEASTWOOD_LIBRARIES}
  Boost::filesystem
  Boost::python${Python3_VERSION_MAJOR}${Python3_VERSION_MINOR}
  Python3::Python
  ${DOONLUNACY_SDL_LIBRARIES}
)

TARGET_LINK_LIBRARIES(doonlunacy ${DOONLUNACY_LIBRARIES})
TARGET_COMPILE_DEFINITIONS(doonlunacy PRIVATE RELATIVE_GAME_DIR="${DOONLUNACY_RELATIVE_GAME_DATA_DIR}")
INSTALL(TARGETS doonlunacy DESTINATION ${CMAKE_INSTALL_BINDIR})

IF(BUILD_UTIL)
  ADD_EXECUTABLE(gamedatautil ${GAMEDATAUTIL_SRCS})
  TARGET_LINK_LIBRARIES(gamedatautil ${DOONLUNACY_LIBRARIES})
  TARGET_COMPILE_DEFINITIONS(gamedatautil PRIVATE
    RELATIVE_GAME_DIR="${DOONLUNACY_UTIL_RELATIVE_GAME_DATA_DIR}")
  INSTALL(TARGETS gamedatautil DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/doonlunacy)
ENDIF()

#ADD_EXECUTABLE(../pakview ${PAKVIEW_SRCS})

