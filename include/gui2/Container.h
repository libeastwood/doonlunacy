#ifndef DUNE_GUI_CONTAINER_H
#define DUNE_GUI_CONTAINER_H

#include "gui2/Widget.h"
#include <list>

class Container: public Widget
{
    public:
	Container();
	virtual ~Container();
        typedef std::list<Widget*> WidgetList;

        virtual void draw(Image& dest, SPoint offset);

		virtual bool handleMotion(SPoint p);
        bool handleWheel(int64_t steps, SPoint p) override;
        void cancelInput() override;
        virtual bool handleButtonDown(uint8_t button, SPoint p);
        virtual bool handleButtonUp(uint8_t button, SPoint p, uint8_t clicks = 1);

        virtual bool handleKeyDown(KeyInput* key);
        virtual bool handleKeyUp(KeyInput* key);

        virtual void addChild(Widget* child);
        virtual void deleteChild(Widget* child);
        virtual void clear() { m_children.clear(); }
        virtual int getChildrenSize();
		virtual bool fadeInChildren(const int fadeAmt = 4);
		virtual bool fadeOutChildren(const int fadeAmt = 4);
		virtual void recolorChildrenByHouse(HOUSETYPE house);
    
    protected:
        WidgetList m_children;    
    
};


#endif // DUNE_GUI_CONTAINER_H
