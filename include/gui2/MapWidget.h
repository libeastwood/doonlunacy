#ifndef DUNE_MAPWIDGET_H
#define DUNE_MAPWIDGET_H

#include "FormationPlanner.h"
#include "Network/MatchSession.h"
#include <functional>

#include "gui2/Widget.h"
#include "GameMan.h"
#include "MapClass.h"

#include "objects/ObjectClass.h"

#include <array>
#include <optional>
#include <set>
#include <vector>
#include <list>

class BuilderClass;

/*!
 *  Widget used to display battle scene
 *  Since we're not using global variables anymore, it's got to have pointers
 *  to structure, unit lists and map.
 */

class MapWidget : public Widget {
  public:
    //! @name constructor & destructor
    //@{
	explicit MapWidget(bool allowPilot = false);
	~MapWidget();
    std::function<bool(const PlayerOrder&)> sendOrder;
    //@}
    void draw(Image& dest, SPoint off);
    
    //! @name widget methods to handle user input
    /*! @note It's possible to have more than one MapWidget at the same time,
     *        but there's a problem with handling keys. As soon as on widget
     *        returns true for event handling, Application will not query another
     *        widget. Unless we think of some explicit method of specifying which 
     *        MapWidget is to handle key down.
     */
    //@{
    bool handleMotion(SPoint p) override;
    void cancelInput() override;
    bool handleKeyDown(KeyInput* key);
    bool handleKeyUp(KeyInput* key);
    bool handleButtonDown(uint8_t button, SPoint p);
    bool handleButtonUp(uint8_t button, SPoint p, uint8_t clicks = 1);

    void setMapPosition(SPoint pos) { m_view = pos; }
    Rect visibleTiles() const;
    void releaseKeyboard();
    bool canToggleCockpit();
    bool inCockpit() const { return !m_pilot.expired(); }
    bool toggleCockpit();
    void updateCamera(float dt);
    void centerMapOn(SPoint tile);
    bool applyExternalView(int x, int y, const std::vector<uint32_t>& ids);
    bool enterExternalCockpit(uint32_t id);
    bool leaveExternalCockpit();
    void applyExternalPilot(float heading, int throttle, bool trigger);
    void neutralExternalPilot();
    bool hasSelection();
    void selectLocalStructure(uint32_t id);
    bool issueUnitOrder(SPoint worldPosition);
    void setOrdersEnabled(bool enabled, bool preserveMode = false);
    std::shared_ptr<BuilderClass> getSelectedBuilder();
    bool isLayingRoad() const { return m_buildingPlacement && m_buildingPlacement->road; }
    void beginBuildingPlacement(uint32_t builderId, std::size_t option);
    void cancelBuildingPlacement() { m_buildingPlacement.reset(); }
    bool isPlacingBuilding() const { return m_buildingPlacement.has_value(); }
    void resetScenario(SPoint pos);
    const char* cycleCityOverlay();
    int cityHudPage() const { return m_cityHudPage; }
    const char* formationName() const { return FormationPlanner::shapeName(m_formation); }
    void cycleFormation();
    const char* cityOverlayName() const;
    //@}

  private:
    FormationPlanner::Shape m_formation = FormationPlanner::Shape::Box;
    void moveInFormation(std::vector<UnitClass*>& units, SPoint destination, bool inPlace);
    bool submit(const PlayerOrder& order);
    void clearSelection();
    void drawCityOverlay(Image& dest, SPoint origin, const Rect& view);
    void drawPlacementFootprint(Image& dest, SPoint origin);
    enum class Overlay { None, Power, Traffic, Pollution, Land, Crime, Population, Windtraps, Count };
    int m_cityHudPage = 0;
    Overlay m_overlay = Overlay::None;
    void pruneSelection();
    void useControlGroup(std::size_t index, KeyModifiers modifiers);
    void selectNextBuilder(bool yard);
    void selectMatchingUnits(bool combat, bool wholeMap);
    void replaceSelection(ObjectMap selection);
  
    bool m_allowPilot;
    std::weak_ptr<UnitClass> m_pilot;
    float m_pilotHeading = 0;
    bool m_trigger = false;
    std::optional<int> m_dragX;
    void leaveCockpit();
    bool m_mouseButtonDown;
    bool m_ordersEnabled = true;
    struct Placement {
        uint32_t builder;
        std::size_t option;
        bool road = false;
        std::optional<SPoint> stroke;
    };
    void paintRoadTo(SPoint tile);
    std::optional<Placement> m_buildingPlacement;
    std::optional<SPoint> m_pointer;
    KeyModifiers m_modPressed;
    SPoint m_selectStart;
    SPoint m_selectEnd;
    Rect m_selectRect;
    std::optional<SPoint> m_panAnchor;
    SPoint m_edgeScroll;
    uint8_t m_scrollKeys = 0;
    float m_scrollRemainder = 0;

    /*!
     *  Specifies offset of displayed map. E.g. m_view equal to (10,10)
     *  Means that the top left cell will have such coordinates.
     *  Bottom right corner is specified by Widget's width and height.
     *  Current view would therefore look like this:
     *  (m_view.x*BLOCKSIZE, m_view.y*BLOCKSIZE, m_view.x*BLOCKSIZE+w, m_view.y*BLOCKSIZE+h)
     *  @note It's a bit clumsy, so I'll have to edit it as soon as I've understood
     *        how everything works. Some sizes are in pixels, whereas some in cells.
     *        It's a bit confusing.
     */
    SPoint m_view;
    ObjectMap m_selectedList;
    std::array<std::set<uint32_t>, 10> m_controlGroups;
};

#endif // DUNE_MAPWIDGET_H
