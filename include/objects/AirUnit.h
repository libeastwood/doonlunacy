#ifndef DUNE_OBJECTS_AIRUNIT_H
#define DUNE_OBJECTS_AIRUNIT_H

#include "objects/UnitClass.h"

class AirUnit : public UnitClass
{
public:
	AirUnit(const PlayerClass& newOwner, const std::string& unitName, uint32_t attribute = 0);

	void checkPos();
    bool isFreeCityPlane() const { return m_freeCityPlane; }
    void markFreeCityPlane() { m_freeCityPlane = true; }

private:
    bool m_freeCityPlane = false;

};

#endif // DUNE_OBJECTS_AIRUNIT_H
