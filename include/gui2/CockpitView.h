#pragma once

class Image;
struct Rect;
class UnitClass;

void drawCockpit(Image& dest, const Rect& viewport, const UnitClass& pilot, float heading, bool paused);
