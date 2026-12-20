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

#include "graphics/managed_surface.h"
#include "graphics/surface.h"
#include "graphics/macgui/macwindowmanager.h"

#include "director/director.h"
#include "director/movie.h"
#include "director/picture.h"
#include "director/window.h"
#include "director/castmember/bitmap.h"
#include "director/castmember/richtext.h"
#include "director/lingo/xtras-cast/textxtra.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-image.h"

namespace Director {

const MethodProto imageMethods[] = {
	{ "copyPixels",				LM::m_copyPixels,			-1, 0,	800 },	// D8
	{ "draw",					LM::m_draw,					-1, 0,	800 },	// D8
	{ "duplicate",				LM::m_duplicate,			 0, 0,	800 },	// D8
	{ "fill",					LM::m_fill,					-1, 0,	800 },	// D8
	{ nullptr, nullptr, 0, 0, 0 }
};

struct RGBColor {
	byte r, g, b;

	bool operator==(const RGBColor &c) const { return r == c.r && g == c.g && b == c.b; }
};

enum ImageShape {
	kImageShapeRect,
	kImageShapeRoundRect,
	kImageShapeOval,
	kImageShapeLine
};

static const struct {
	const char *name;
	InkType ink;
} inkNames[] = {
	{ "copy",					kInkTypeCopy },
	{ "transparent",			kInkTypeTransparent },
	{ "reverse",				kInkTypeReverse },
	{ "ghost",					kInkTypeGhost },
	{ "notCopy",				kInkTypeNotCopy },
	{ "notTransparent",			kInkTypeNotTrans },
	{ "notReverse",				kInkTypeNotReverse },
	{ "notGhost",				kInkTypeNotGhost },
	{ "blend",					kInkTypeBlend },
	{ "addPin",					kInkTypeAddPin },
	{ "add",					kInkTypeAdd },
	{ "subtractPin",			kInkTypeSubPin },
	{ "backgroundTransparent",	kInkTypeBackgndTrans },
	{ "lightest",				kInkTypeLight },
	{ "subtract",				kInkTypeSub },
	{ "darkest",				kInkTypeDark },
	{ "lighten",				kInkTypeLighten },
	{ "darken",					kInkTypeDarken },
};

static int roundCoord(const Datum &d) {
	return (int)round(d.asFloat());
}

static bool datumToRect(const Datum &d, int *rect) {
	if (d.type != RECT)
		return false;
	for (int i = 0; i < 4; i++)
		rect[i] = roundCoord(d.u.farr->arr[i]);
	return true;
}

// Reads a rect given as rect, as two points or as four numbers. Returns the number of arguments used.
static uint argsToRect(const Common::Array<Datum> &args, int *rect) {
	if (args.size() >= 1 && datumToRect(args[0], rect))
		return 1;
	if (args.size() >= 2 && args[0].type == POINT && args[1].type == POINT) {
		for (int i = 0; i < 4; i++)
			rect[i] = roundCoord(args[i / 2].u.farr->arr[i % 2]);
		return 2;
	}
	if (args.size() >= 4 && args[0].isNumeric() && args[1].isNumeric() && args[2].isNumeric() && args[3].isNumeric()) {
		for (int i = 0; i < 4; i++)
			rect[i] = roundCoord(args[i]);
		return 4;
	}
	return 0;
}

class ImageWriter {
public:
	ImageWriter(const ImageView &view) : _view(view), _last(), _lastColor(0), _cached(false) {}

	RGBColor get(int x, int y) const {
		const void *ptr = _view.surface->getBasePtr(x, y);
		RGBColor c = { 0, 0, 0 };
		switch (_view.surface->format.bytesPerPixel) {
		case 1:
			return lookup(*(const byte *)ptr);
		case 2:
			_view.surface->format.colorToRGB(*(const uint16 *)ptr, c.r, c.g, c.b);
			break;
		default:
			_view.surface->format.colorToRGB(*(const uint32 *)ptr, c.r, c.g, c.b);
			break;
		}
		return c;
	}

	void set(int x, int y, const RGBColor &c) {
		if (!_cached || !(c == _last)) {
			_lastColor = match(c);
			_last = c;
			_cached = true;
		}

		void *ptr = _view.surface->getBasePtr(x, y);
		switch (_view.surface->format.bytesPerPixel) {
		case 1:
			*(byte *)ptr = _lastColor;
			break;
		case 2:
			*(uint16 *)ptr = _lastColor;
			break;
		default:
			*(uint32 *)ptr = _lastColor;
			break;
		}
	}

	RGBColor lookup(byte index) const {
		RGBColor c = { 0, 0, 0 };
		if (_view.palette && index < _view.paletteCount) {
			c.r = _view.palette[index * 3];
			c.g = _view.palette[index * 3 + 1];
			c.b = _view.palette[index * 3 + 2];
		}
		return c;
	}

private:
	uint32 match(const RGBColor &c) const {
		if (_view.surface->format.bytesPerPixel != 1)
			return _view.surface->format.RGBToColor(c.r, c.g, c.b);

		uint32 best = 0;
		int bestDist = 0x7fffffff;
		for (int i = 0; i < _view.paletteCount && bestDist; i++) {
			RGBColor p = lookup(i);
			int dr = p.r - c.r, dg = p.g - c.g, db = p.b - c.b;
			int dist = dr * dr + dg * dg + db * db;
			if (dist < bestDist) {
				bestDist = dist;
				best = i;
			}
		}
		return best;
	}

	const ImageView &_view;
	RGBColor _last;
	uint32 _lastColor;
	bool _cached;
};

// Colors are either tagged RGB values, see LB::b_rgb(), or palette indices
static RGBColor datumToRGB(const Datum &d, const ImageView &view) {
	uint32 color = (uint32)d.asInt();
	if ((color >> 24) == kColorRGB) {
		RGBColor c = { (byte)(color >> 16), (byte)(color >> 8), (byte)color };
		return c;
	}

	RGBColor c = { 0, 0, 0 };
	const byte *palette = view.palette;
	int count = view.paletteCount;
	if (!palette) {
		palette = g_director->getPalette();
		count = g_director->getPaletteColorCount();
	}
	int index = color & 0xff;
	if (palette && index < count) {
		c.r = palette[index * 3];
		c.g = palette[index * 3 + 1];
		c.b = palette[index * 3 + 2];
	}
	return c;
}

static byte applyInk(InkType ink, byte src, byte dst, byte fore, byte back) {
	switch (ink) {
	case kInkTypeTransparent:
		return dst & src;
	case kInkTypeReverse:
		return dst ^ ~src;
	case kInkTypeGhost:
		return dst | ~src;
	case kInkTypeNotCopy:
		return ~src;
	case kInkTypeNotTrans:
		return dst & ~src;
	case kInkTypeNotReverse:
		return dst ^ src;
	case kInkTypeNotGhost:
		return dst | src;
	case kInkTypeAddPin:
		return MIN(dst + src, 255);
	case kInkTypeAdd:
		return dst + src;
	case kInkTypeSubPin:
		return MAX(dst - src, 0);
	case kInkTypeSub:
		return dst - src;
	case kInkTypeLight:
		return MAX(dst, src);
	case kInkTypeDark:
		return MIN(dst, src);
	case kInkTypeLighten:
	case kInkTypeDarken:
		{
			// These replace the destination: the background color filters the source
			// and the foreground color is added to it
			int filter = back * 256 / 255;
			int add = fore * 256 / 255;
			if (ink == kInkTypeLighten)
				add += 256 - filter;
			return MIN((src * filter >> 8) + add, 255);
		}
	default:
		return src;
	}
}

static bool insideShape(ImageShape shape, const int *rect, int x, int y) {
	int w = rect[2] - rect[0];
	int h = rect[3] - rect[1];
	int px = x - rect[0];
	int py = y - rect[1];
	if (w <= 0 || h <= 0 || px < 0 || py < 0 || px >= w || py >= h)
		return false;

	if (shape == kImageShapeRoundRect) {
		const int arc = 12;
		int aw = MIN(arc, w);
		int ah = MIN(arc, h);
		if (px >= w - aw / 2)
			px -= w - aw;
		else if (px >= aw / 2)
			return true;
		if (py >= h - ah / 2)
			py -= h - ah;
		else if (py >= ah / 2)
			return true;
		w = aw;
		h = ah;
	} else if (shape != kImageShapeOval) {
		return true;
	}

	// Distance of the pixel's center from the center of the ellipse
	double dx = (2 * px + 1 - w) / (double)w;
	double dy = (2 * py + 1 - h) / (double)h;
	return dx * dx + dy * dy <= 1.0;
}

ImageObject::ImageObject(int width, int height, int depth) : Object<ImageObject>("image") {
	_objType = kImageObj;
	_depth = depth;

	_picture = new Picture();
	if (depth <= 8) {
		CastMemberID clut = g_director->getCurrentMovie()->_defaultPalette;
		const PaletteV4 *palette = g_director->getPalette(clut);
		if (!palette) {
			clut = CastMemberID(kClutSystemMac, -1);
			palette = g_director->getPalette(clut);
		}
		_clut = clut;
		_external = true;
		_picture->_surface.create(width, height, Graphics::PixelFormat::createFormatCLUT8());
		if (palette) {
			_picture->_paletteColors = palette->length;
			memcpy(_picture->_palette, palette->palette, _picture->getPaletteSize());
		}
		memset(_picture->_surface.getPixels(), 0, _picture->_surface.pitch * height);
	} else {
		_picture->_surface.create(width, height, Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0));
		memset(_picture->_surface.getPixels(), 0xff, _picture->_surface.pitch * height);
	}
}

ImageObject::ImageObject(const CastMemberID &member) : Object<ImageObject>("image") {
	_objType = kImageObj;
	_memberID = member;
}

ImageObject::ImageObject(Window *window) : Object<ImageObject>("image") {
	_objType = kImageObj;
	_window = window;
	_window->incRefCount();
}

ImageObject::ImageObject(const ImageObject &image) : Object<ImageObject>(image) {
	// The copy always owns its pixels
	ImageView view;
	if (const_cast<ImageObject &>(image).getView(view))
		create(view);
}

ImageObject::~ImageObject() {
	if (_window)
		_window->decRefCount();
	if (_alpha) {
		_alpha->free();
		delete _alpha;
	}
	delete _picture;
}

void ImageObject::create(const ImageView &view) {
	_picture = new Picture(*view.surface, view.palette, view.paletteCount);
	if (view.alpha) {
		_alpha = new Graphics::Surface();
		_alpha->copyFrom(*view.alpha);
	}
	_depth = view.depth;
	_clut = view.clut;
	_external = view.external;
}

bool ImageObject::getView(ImageView &view) {
	if (_window) {
		view.surface = _window->getSurface()->surfacePtr();
		view.depth = view.surface->format.bytesPerPixel * 8;
		if (view.depth == 8) {
			view.palette = g_director->getPalette();
			view.paletteCount = g_director->getPaletteColorCount();
			view.external = true;
		}
	} else if (_picture) {
		view.surface = &_picture->_surface;
		view.alpha = _alpha;
		view.depth = _depth;
		view.clut = _clut;
		view.external = _external;
		if (view.surface->format.bytesPerPixel == 1) {
			view.palette = _picture->_palette;
			view.paletteCount = _picture->getPaletteCount();
		}
	} else {
		CastMember *member = g_director->getCurrentMovie()->getCastMember(_memberID);
		if (!member)
			return false;
		member->load();
		if (member->_type == kCastBitmap) {
			BitmapCastMember *bitmap = (BitmapCastMember *)member;
			if (!bitmap->_picture)
				return false;
			view.surface = &bitmap->_picture->_surface;
			view.alpha = (bitmap->_updateFlags & BitmapCastMember::kFlagFollowAlpha) ? bitmap->_alpha : nullptr;
			view.depth = bitmap->_bitsPerPixel;
			view.clut = bitmap->_clut;
			view.external = bitmap->_external;
			if (view.surface->format.bytesPerPixel == 1)
				bitmap->getImagePalette(view.palette, view.paletteCount);
		} else if (member->_type == kCastRichText) {
			RichTextCastMember *text = (RichTextCastMember *)member;
			if (!text->_pictureWithBg)
				return false;
			view.surface = &text->_pictureWithBg->_surface;
			view.depth = 32;
		} else if (TextXtraCastMember *text = dynamic_cast<TextXtraCastMember *>(member)) {
			view.surface = const_cast<Graphics::Surface *>(text->getImage());
			if (!view.surface)
				return false;
			view.depth = view.surface->format.bytesPerPixel * 8;
			if (view.depth == 8) {
				view.palette = g_director->getPalette();
				view.paletteCount = g_director->getPaletteColorCount();
				view.external = true;
			}
		}
	}
	return view.surface && view.surface->getPixels();
}

void ImageObject::changed(const Common::Rect &rect) {
	if (rect.isEmpty())
		return;

	if (_window) {
		_window->addDirtyRect(rect);
	} else if (!_picture) {
		CastMember *member = g_director->getCurrentMovie()->getCastMember(_memberID);
		if (member && member->_type == kCastBitmap)
			((BitmapCastMember *)member)->imageChanged();
	}
}

bool ImageObject::hasProp(const Common::String &propName) {
	return propName.equalsIgnoreCase("rect") || propName.equalsIgnoreCase("width") ||
		propName.equalsIgnoreCase("height") || propName.equalsIgnoreCase("depth");
}

Datum ImageObject::getProp(const Common::String &propName) {
	ImageView view;
	if (!getView(view))
		return Datum();

	if (propName.equalsIgnoreCase("rect"))
		return Datum(Common::Rect(view.surface->w, view.surface->h));
	if (propName.equalsIgnoreCase("width"))
		return Datum((int)view.surface->w);
	if (propName.equalsIgnoreCase("height"))
		return Datum((int)view.surface->h);
	if (propName.equalsIgnoreCase("depth"))
		return Datum(view.depth);
	return Datum();
}

Common::String ImageObject::asString() {
	return Common::String::format("<image:%p>", (void *)this);
}

bool ImageObject::copyPixels(Common::Array<Datum> &args) {
	if (args.size() < 3 || args[0].type != OBJECT || args[0].u.obj->getObjType() != kImageObj)
		return false;

	// x0/y0 is where the top left corner of the source goes, x1/y1 the bottom right one
	int to[4];
	if (!datumToRect(args[1], to)) {
		if (args[1].type != ARRAY || args[1].u.farr->arr.size() < 4)
			return false;
		int quad[4][2];
		for (int i = 0; i < 4; i++) {
			const Datum &corner = args[1].u.farr->arr[i];
			if (!corner.isArray() || corner.u.farr->arr.size() < 2)
				return false;
			quad[i][0] = roundCoord(corner.u.farr->arr[0]);
			quad[i][1] = roundCoord(corner.u.farr->arr[1]);
		}
		if (quad[0][0] != quad[3][0] || quad[1][0] != quad[2][0] || quad[0][1] != quad[1][1] || quad[2][1] != quad[3][1])
			warning("STUB: ImageObject::copyPixels(): Quad isn't a rectangle, drawing it as one");
		to[0] = quad[0][0];
		to[1] = quad[0][1];
		to[2] = quad[2][0];
		to[3] = quad[2][1];
	}

	int from[4];
	if (!datumToRect(args[2], from))
		return false;

	ImageView dstView, srcView;
	if (!getView(dstView) || !((ImageObject *)args[0].u.obj)->getView(srcView))
		return false;

	InkType ink = kInkTypeCopy;
	int blend = 256;
	RGBColor fore = { 0, 0, 0 };
	RGBColor back = { 255, 255, 255 };
	if (args.size() >= 4 && args[3].type == PARRAY) {
		for (auto &it : args[3].u.parr->arr) {
			Common::String name = it.p.asString();
			if (name.equalsIgnoreCase("ink")) {
				if (it.v.type == SYMBOL) {
					for (auto &inkName : inkNames) {
						if (it.v.u.s->equalsIgnoreCase(inkName.name))
							ink = inkName.ink;
					}
				} else {
					ink = (InkType)it.v.asInt();
				}
			} else if (name.equalsIgnoreCase("blend")) {
				blend = (it.v.asInt() * 256 + 50) / 100;
			} else if (name.equalsIgnoreCase("blendLevel")) {
				blend = (it.v.asInt() * 256 + 128) / 255;
			} else if (name.equalsIgnoreCase("color")) {
				fore = datumToRGB(it.v, dstView);
			} else if (name.equalsIgnoreCase("bgColor")) {
				back = datumToRGB(it.v, dstView);
			} else {
				warning("STUB: ImageObject::copyPixels(): Property #%s is not supported", name.c_str());
			}
		}
	}

	// Below full opacity the ink is replaced by blend
	blend = CLIP(blend, 0, 256);
	if (blend < 256 && ink != kInkTypeBackgndTrans)
		ink = kInkTypeBlend;

	const int dw = to[2] - to[0], dh = to[3] - to[1];
	const int sw = from[2] - from[0], sh = from[3] - from[1];
	if (!dw || !dh || sw <= 0 || sh <= 0)
		return true;

	Graphics::Surface copy;
	if (srcView.surface == dstView.surface) {
		copy.copyFrom(*srcView.surface);
		srcView.surface = &copy;
	}

	const ImageWriter src(srcView);
	ImageWriter dst(dstView);

	const int left = MAX(MIN(to[0], to[2]), 0);
	const int top = MAX(MIN(to[1], to[3]), 0);
	const int right = MIN<int>(MAX(to[0], to[2]), dstView.surface->w);
	const int bottom = MIN<int>(MAX(to[1], to[3]), dstView.surface->h);

	for (int y = top; y < bottom; y++) {
		const int sy = from[1] + (int)((2 * (int64)(y - to[1]) + 1) * sh / (2 * dh));
		if (sy < 0 || sy >= srcView.surface->h)
			continue;

		for (int x = left; x < right; x++) {
			const int sx = from[0] + (int)((2 * (int64)(x - to[0]) + 1) * sw / (2 * dw));
			if (sx < 0 || sx >= srcView.surface->w)
				continue;

			const RGBColor s = src.get(sx, sy);
			if (ink == kInkTypeBackgndTrans && s == back)
				continue;

			int opacity = blend;
			if (srcView.alpha)
				opacity = opacity * *(const byte *)srcView.alpha->getBasePtr(sx, sy) / 255;
			if (!opacity)
				continue;

			RGBColor d = { 0, 0, 0 };
			if (opacity < 256 || (ink != kInkTypeCopy && ink != kInkTypeBackgndTrans))
				d = dst.get(x, y);

			RGBColor c = {
				applyInk(ink, s.r, d.r, fore.r, back.r),
				applyInk(ink, s.g, d.g, fore.g, back.g),
				applyInk(ink, s.b, d.b, fore.b, back.b)
			};
			if (opacity < 256) {
				c.r = (c.r * opacity + d.r * (256 - opacity)) >> 8;
				c.g = (c.g * opacity + d.g * (256 - opacity)) >> 8;
				c.b = (c.b * opacity + d.b * (256 - opacity)) >> 8;
			}
			dst.set(x, y, c);
		}
	}

	copy.free();
	if (right > left && bottom > top)
		changed(Common::Rect(left, top, right, bottom));
	return true;
}

// Reads what may follow the rect in fill() and draw(): a color, a property list, or both
static void readShapeArgs(const Common::Array<Datum> &args, uint pos, const ImageView &view, ImageShape &shape, int &lineSize, RGBColor &color) {
	if (pos < args.size() && args[pos].type != PARRAY)
		color = datumToRGB(args[pos++], view);
	if (pos >= args.size() || args[pos].type != PARRAY)
		return;

	for (auto &it : args[pos].u.parr->arr) {
		Common::String name = it.p.asString();
		if (name.equalsIgnoreCase("color")) {
			color = datumToRGB(it.v, view);
		} else if (name.equalsIgnoreCase("lineSize")) {
			lineSize = it.v.asInt();
		} else if (name.equalsIgnoreCase("shapeType")) {
			Common::String type = it.v.asString();
			if (type.equalsIgnoreCase("rect"))
				shape = kImageShapeRect;
			else if (type.equalsIgnoreCase("roundRect"))
				shape = kImageShapeRoundRect;
			else if (type.equalsIgnoreCase("oval"))
				shape = kImageShapeOval;
			else if (type.equalsIgnoreCase("line"))
				shape = kImageShapeLine;
		}
	}
}

bool ImageObject::fill(Common::Array<Datum> &args) {
	int rect[4];
	uint pos = argsToRect(args, rect);
	ImageView view;
	if (!pos || !getView(view))
		return false;

	ImageShape shape = kImageShapeRect;
	int lineSize = 0;
	RGBColor color = { 255, 255, 255 };
	readShapeArgs(args, pos, view, shape, lineSize, color);
	if (lineSize > 0)
		warning("STUB: ImageObject::fill(): The border isn't drawn");

	Common::Rect area(view.surface->w, view.surface->h);
	if (rect[0] >= rect[2] || rect[1] >= rect[3] || rect[0] >= area.right || rect[1] >= area.bottom || rect[2] <= 0 || rect[3] <= 0)
		return true;
	area = Common::Rect(MAX(rect[0], 0), MAX(rect[1], 0), MIN<int>(rect[2], area.right), MIN<int>(rect[3], area.bottom));

	ImageWriter dst(view);
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			if (insideShape(shape, rect, x, y))
				dst.set(x, y, color);
		}
	}
	changed(area);
	return true;
}

bool ImageObject::draw(Common::Array<Datum> &args) {
	int rect[4];
	uint pos = argsToRect(args, rect);
	ImageView view;
	if (!pos || !getView(view))
		return false;

	ImageShape shape = kImageShapeLine;
	int lineSize = 1;
	RGBColor color = { 255, 255, 255 };
	readShapeArgs(args, pos, view, shape, lineSize, color);
	if (lineSize <= 0)
		return true;

	const Common::Rect bounds(view.surface->w, view.surface->h);
	ImageWriter dst(view);

	if (shape != kImageShapeLine) {
		// The pen stays inside of the rect
		const int inner[4] = { rect[0] + lineSize, rect[1] + lineSize, rect[2] - lineSize, rect[3] - lineSize };
		for (int y = MAX(rect[1], 0); y < MIN<int>(rect[3], bounds.bottom); y++) {
			for (int x = MAX(rect[0], 0); x < MIN<int>(rect[2], bounds.right); x++) {
				if (insideShape(shape, rect, x, y) && !insideShape(shape, inner, x, y))
					dst.set(x, y, color);
			}
		}
	} else {
		// The right and bottom end of a line are exclusive, unless it is horizontal or vertical
		if (rect[3] < rect[1]) {
			SWAP(rect[0], rect[2]);
			SWAP(rect[1], rect[3]);
		}
		if (rect[0] == rect[2])
			rect[2] += lineSize;
		else if (rect[1] == rect[3])
			rect[3] += lineSize;

		int x = rect[2] < rect[0] ? rect[0] - 1 : rect[0];
		int y = rect[1];
		const int x1 = rect[2] < rect[0] ? rect[2] : rect[2] - 1;
		const int y1 = rect[3] - 1;
		const int dx = ABS(x1 - x), dy = -ABS(y1 - y);
		const int stepX = x < x1 ? 1 : -1, stepY = y < y1 ? 1 : -1;
		int err = dx + dy;
		while (true) {
			for (int py = y; py < y + lineSize; py++) {
				for (int px = x; px < x + lineSize; px++) {
					if (bounds.contains(px, py))
						dst.set(px, py, color);
				}
			}
			if (x == x1 && y == y1)
				break;
			const int err2 = 2 * err;
			if (err2 >= dy) {
				err += dy;
				x += stepX;
			}
			if (err2 <= dx) {
				err += dx;
				y += stepY;
			}
		}
	}

	changed(bounds);
	return true;
}

static void callImageMethod(const char *name, bool (ImageObject::*method)(Common::Array<Datum> &), int nargs) {
	ImageObject *me = static_cast<ImageObject *>(g_lingo->_state->me.u.obj);

	Common::Array<Datum> args(nargs);
	for (int i = nargs - 1; i >= 0; i--)
		args[i] = g_lingo->pop();

	bool res = (me->*method)(args);
	if (!res)
		warning("ImageObject::%s(): Invalid arguments or image", name);
	g_lingo->push(res ? 1 : 0);
}

void LM::m_copyPixels(int nargs) {
	callImageMethod("copyPixels", &ImageObject::copyPixels, nargs);
}

void LM::m_fill(int nargs) {
	callImageMethod("fill", &ImageObject::fill, nargs);
}

void LM::m_draw(int nargs) {
	callImageMethod("draw", &ImageObject::draw, nargs);
}

void LM::m_duplicate(int nargs) {
	g_lingo->dropStack(nargs);
	ImageObject *me = static_cast<ImageObject *>(g_lingo->_state->me.u.obj);
	g_lingo->push(Datum(me->clone()));
}

} // End of namespace Director
