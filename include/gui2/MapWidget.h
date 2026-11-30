#ifndef DUNE_MAPWIDGET_H
#define DUNE_MAPWIDGET_H

#include "gui2/Widget.h"
#include "GameMan.h"
#include "MapClass.h"

#include "objects/ObjectClass.h"

#include <array>
#include <optional>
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
	MapWidget();
	~MapWidget();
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
    bool handleButtonUp(uint8_t button, SPoint p);    

    void setMapPosition(SPoint pos) { m_view = pos; }
    Rect visibleTiles() const;
    void updateCamera(float dt);
    void centerMapOn(SPoint tile);
    bool issueUnitOrder(SPoint worldPosition);
    void setOrdersEnabled(bool enabled);
    std::shared_ptr<BuilderClass> getSelectedBuilder();
    void beginBuildingPlacement(uint32_t builderId, std::size_t option);
    bool isPlacingBuilding() const { return m_buildingPlacement.has_value(); }
    void resetScenario(SPoint pos);
    //@}

  private:
    void clearSelection();
    void pruneSelection();
    void useControlGroup(std::size_t index, bool save);
  
    bool m_mouseButtonDown;
    bool m_ordersEnabled = true;
    struct Placement { uint32_t builder; std::size_t option; };
    std::optional<Placement> m_buildingPlacement;
    KeyModifiers m_modPressed;
    SPoint m_selectStart;
    SPoint m_selectEnd;
    Rect m_selectRect;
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
    std::array<std::vector<uint32_t>, 10> m_controlGroups;
};

#endif // DUNE_MAPWIDGET_H
