/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef DIRECTOR_LINGO_LINGO_IMAGE_H
#define DIRECTOR_LINGO_LINGO_IMAGE_H

#include "director/lingo/lingo-object.h"

namespace Graphics {
struct Surface;
}

namespace Director {

class BitmapCastMember;
class Window;
struct Picture;

// The pixels an image object currently stands for
struct ImageView {
	Graphics::Surface *surface = nullptr;
	Graphics::Surface *alpha = nullptr;
	const byte *palette = nullptr;	// only for 8-bit surfaces
	int paletteCount = 0;
	int depth = 0;
	CastMemberID clut;
	bool external = false;
};

// D8 image object. It either owns its pixels or refers to those of a cast member or a window,
// in which case drawing into it changes the member or window.
class ImageObject : public Object<ImageObject> {
public:
	ImageObject(int width, int height, int depth);
	ImageObject(const CastMemberID &member);
	ImageObject(Window *window);
	ImageObject(const ImageObject &image);
	~ImageObject() override;

	bool hasProp(const Common::String &propName) override;
	Datum getProp(const Common::String &propName) override;
	Common::String asString() override;

	bool getView(ImageView &view);

	// Arguments are given without the image itself
	bool copyPixels(Common::Array<Datum> &args);
	bool fill(Common::Array<Datum> &args);
	bool draw(Common::Array<Datum> &args);

private:
	void create(const ImageView &view);
	void changed(const Common::Rect &rect);

	CastMemberID _memberID;
	Window *_window = nullptr;

	Picture *_picture = nullptr;
	Graphics::Surface *_alpha = nullptr;
	int _depth = 0;
	CastMemberID _clut;
	bool _external = false;
};

namespace LM {

void m_copyPixels(int nargs);
void m_draw(int nargs);
void m_duplicate(int nargs);
void m_fill(int nargs);

} // End of namespace LM

extern const MethodProto imageMethods[];

} // End of namespace Director

#endif
