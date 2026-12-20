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

#include "common/endian.h"

#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/mactext.h"
#include "graphics/macgui/macwindowmanager.h"

#include "director/director.h"
#include "director/cast.h"
#include "director/movie.h"
#include "director/castmember/xtra.h"
#include "director/lingo/lingo-image.h"
#include "director/lingo/lingo-the.h"
#include "director/lingo/xtras-cast/textxtra.h"
#include "director/window.h"

namespace Director {

namespace TextXtra {

static bool isHexDigit(byte c) {
	return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

static uint hexValue(byte c) {
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return c - 'a' + 10;
}

// XMED payload is an ASCII-hex serialized Hermes-Paige document:
// "FFFF" header, then 0x00 <hex length> ',' <text>, then style runs.
bool decodeXMED(const Common::Array<byte> &data, Common::String &text) {
	uint32 size = data.size();
	if (size < 4 || memcmp(data.data(), "FFFF", 4) != 0)
		return false;

	for (uint32 i = 0; i + 2 < size; i++) {
		if (data[i] != 0x00)
			continue;

		uint32 j = i + 1;
		uint32 len = 0;
		int digits = 0;
		while (j < size && isHexDigit(data[j]) && digits < 6) {
			len = len * 16 + hexValue(data[j]);
			j++;
			digits++;
		}

		if (digits == 0 || len == 0 || j >= size || data[j] != ',')
			continue;
		j++;

		if (j + len > size)
			continue;

		uint32 printable = 0;
		for (uint32 k = 0; k < len; k++) {
			byte c = data[j + k];
			if ((c >= 0x20 && c <= 0x7e) || c >= 0x80 || c == '\r' || c == '\n' || c == '\t')
				printable++;
		}

		if (printable * 5 < len * 4)
			continue;

		text = Common::String((const char *)&data[j], len);
		return true;
	}
	return false;
}

// Numbers are stored as 0x01 <hex> (16 bit) or 0x02 <hex> (32 bit). 0x81 and
// 0x82 repeat the last number of that size, 0xc1 <n> and 0xc2 <n> repeat it n times.
// 0x00 <hex length> ',' starts a block of raw bytes.
static bool decodeXMEDSection(const byte *data, uint32 size, Common::Array<int32> &numbers, Common::Array<Common::String> &blocks) {
	int32 last[2] = { 0, 0 };
	uint32 pos = 0;

	while (pos < size) {
		byte c = data[pos++];
		switch (c) {
		case 0x00:
		case 0x01:
		case 0x02:
			{
				bool negative = c && pos < size && data[pos] == '-';
				if (negative)
					pos++;
				uint32 value = 0;
				while (pos < size && isHexDigit(data[pos]))
					value = value * 16 + hexValue(data[pos++]);

				if (c) {
					last[c - 1] = negative ? -(int32)value : (int32)value;
					numbers.push_back(last[c - 1]);
				} else {
					if (pos >= size || data[pos] != ',' || value > size - pos - 1)
						return false;
					blocks.push_back(Common::String((const char *)&data[pos + 1], value));
					pos += value + 1;
				}
			}
			break;
		case 0x81:
		case 0x82:
			numbers.push_back(last[c - 0x81]);
			break;
		case 0xc1:
		case 0xc2:
			if (pos >= size)
				return false;
			for (int i = data[pos++]; i > 0; i--)
				numbers.push_back(last[c - 0xc1]);
			break;
		default:
			return false;
		}
	}
	return true;
}

// Each section starts with 0x03 <4 digits id> <8 digits size + 1> <8 digits number of records>
void decodeXMEDStyles(const Common::Array<byte> &data, XMEDInfo &info) {
	const uint32 kHeaderSize = 21;
	const uint32 kStyleSize = 77;

	uint32 pos = 0;
	while (pos < data.size() && data[pos] != 0x03)
		pos++;

	Common::Array<uint32> fontIds;
	Common::Array<Common::String> fonts;

	while (pos + kHeaderSize <= data.size() && data[pos] == 0x03) {
		uint32 fields[3] = { 0, 0, 0 };
		for (uint32 i = 0; i < kHeaderSize - 1; i++) {
			if (!isHexDigit(data[pos + 1 + i]))
				return;
			uint32 &field = fields[i < 4 ? 0 : (i < 12 ? 1 : 2)];
			field = field * 16 + hexValue(data[pos + 1 + i]);
		}
		pos += kHeaderSize;
		uint32 size = fields[1] - 1;
		uint32 count = fields[2];
		if (!fields[1] || size > data.size() - pos)
			return;

		Common::Array<int32> numbers;
		Common::Array<Common::String> blocks;

		switch (fields[0]) {
		case 0x0000:	// Document
			if (!decodeXMEDSection(&data[pos], size, numbers, blocks) || numbers.size() < 33)
				break;
			info.windows = (numbers[1] & 0x100) != 0;
			info.bgR = numbers[30] >> 8;
			info.bgG = numbers[31] >> 8;
			info.bgB = numbers[32] >> 8;
			break;
		case 0x0004:	// Style runs
			if (!decodeXMEDSection(&data[pos], size, numbers, blocks))
				break;
			for (uint32 i = 0; i + 1 < numbers.size(); i += 2)
				info.runs.push_back({ (uint32)numbers[i], (uint32)numbers[i + 1] });
			break;
		case 0x0006:	// Styles
			if (!decodeXMEDSection(&data[pos], size, numbers, blocks))
				break;
			for (uint32 i = 0; i < count && (i + 1) * kStyleSize <= numbers.size(); i++) {
				const int32 *record = &numbers[i * kStyleSize];
				XMEDStyle style;
				style.r = record[10];
				style.g = record[11];
				style.b = record[12];
				style.fontSize = record[19] >> 16;
				style.bold = record[40] != 0;
				info.styles.push_back(style);
				fontIds.push_back(record[1]);
			}
			break;
		case 0x0008:	// Fonts, with two names each, stored as Pascal strings
			if (!decodeXMEDSection(&data[pos], size, numbers, blocks))
				break;
			for (uint32 i = 0; i < blocks.size(); i += 2) {
				uint32 len = blocks[i].empty() ? 0 : MIN<uint32>((byte)blocks[i][0], blocks[i].size() - 1);
				fonts.push_back(len ? blocks[i].substr(1, len) : Common::String());
			}
			break;
		default:
			break;
		}
		pos += size;
	}

	for (uint32 i = 0; i < info.styles.size(); i++) {
		if (fontIds[i] < fonts.size())
			info.styles[i].fontName = fonts[fontIds[i]];
	}
}

// 76-byte "text" payload observed in Physikus (D7): BE32 height at
// offset 36, width at offset 40, mirroring the authored xtraRect.
bool parseXtraData(const Common::Array<byte> &data, Common::Rect &rect) {
	if (data.size() < 44)
		return false;

	int32 h = READ_BE_INT32(&data[36]);
	int32 w = READ_BE_INT32(&data[40]);
	if (w <= 0 || h <= 0 || w > 0x4000 || h > 0x4000)
		return false;

	rect = Common::Rect((int16)w, (int16)h);
	return true;
}

CastMember *createCastMember(Cast *cast, uint16 castId, XtraCastMember *xtra) {
	return new TextXtraCastMember(cast, castId, *xtra);
}

} // End of namespace TextXtra

TextXtraCastMember::TextXtraCastMember(Cast *cast, uint16 castId, XtraCastMember &source)
		: CastMember(cast, castId) {
	// Not kCastText: the engine casts kCastText members to TextCastMember
	_type = kCastXtra;

	Common::Rect rect;
	if (TextXtra::parseXtraData(source.getXtraData(), rect))
		_initialRect = rect;
}

TextXtraCastMember::TextXtraCastMember(Cast *cast, uint16 castId, TextXtraCastMember &source)
		: CastMember(cast, castId) {
	_type = kCastXtra;
	_initialRect = source._initialRect;
	_boundingRect = source._boundingRect;
	_text = source._text;
	_ftext = source._ftext;
	_format = source._format;
	_bgR = source._bgR;
	_bgG = source._bgG;
	_bgB = source._bgB;
	_loaded = source._loaded;
	if (cast == source._cast)
		_children = source._children;
}

TextXtraCastMember::~TextXtraCastMember() {
	clearImage();
}

void TextXtraCastMember::clearImage() {
	if (_image) {
		_image->free();
		delete _image;
		_image = nullptr;
	}
}

const Graphics::Surface *TextXtraCastMember::getImage() {
	load();
	if (!_image) {
		Common::Rect bbox(_initialRect.width(), _initialRect.height());
		Graphics::MacWidget *widget = createWidget(bbox, nullptr, kCastMemberSprite);
		if (!widget)
			return nullptr;
		_image = new Graphics::Surface();
		_image->copyFrom(widget->getSurface()->rawSurface());
		delete widget;
	}
	return _image;
}

void TextXtraCastMember::load() {
	if (_loaded)
		return;

	for (auto &it : _children) {
		if (it.tag != MKTAG('X', 'M', 'E', 'D'))
			continue;

		if (!_cast->getArchive()->hasResource(it.tag, it.index)) {
			warning("TextXtraCastMember::load(): XMED %d not found", it.index);
			break;
		}
		Common::SeekableReadStreamEndian *r = _cast->getArchive()->getResource(it.tag, it.index);
		Common::Array<byte> data(r->size());
		r->read(data.data(), r->size());
		delete r;

		Common::String text;
		if (TextXtra::decodeXMED(data, text)) {
			TextXtra::XMEDInfo info;
			TextXtra::decodeXMEDStyles(data, info);
			applyStyles(text, info);
			debugC(3, kDebugText, "TextXtraCastMember::load(): XMED %d: '%s'", it.index, text.c_str());
		} else {
			warning("TextXtraCastMember::load(): XMED %d not decoded", it.index);
		}
		break;
	}

	_loaded = true;
}

void TextXtraCastMember::applyStyles(const Common::String &text, const TextXtra::XMEDInfo &info) {
	// The text is stored in the encoding of the platform the movie was authored on
	Common::CodePage encoding = info.windows ? Common::kWindows1252 : Common::kMacRoman;

	_text = Common::U32String(text, encoding);
	_bgR = info.bgR;
	_bgG = info.bgG;
	_bgB = info.bgB;

	// We only have Mac fonts, so always use the Win => Mac font mappings
	Cast *mapCast = _cast;
	if (mapCast->_fontXPlatformMap.empty() && _cast->getMovie())
		mapCast = _cast->getMovie()->getCast();

	_ftext.clear();
	_format.clear();
	uint32 pos = 0;
	for (auto &run : info.runs) {
		if (run.offset < pos || run.offset >= text.size() || run.style >= info.styles.size())
			break;

		_ftext += Common::U32String(text.substr(pos, run.offset - pos), encoding);
		pos = run.offset;

		const TextXtra::XMEDStyle &style = info.styles[run.style];
		Common::String fontName = style.fontName;
		if (mapCast->_fontXPlatformMap.contains(fontName))
			fontName = mapCast->_fontXPlatformMap[fontName]->toFont;

		uint16 fontId = g_director->_wm->_fontMan->registerFontName(fontName);
		Common::U32String format = Common::String::format("\001\016%04x%02x%04x%04x%04x%04x", fontId, style.bold ? Graphics::kMacFontBold : 0,
			style.fontSize, style.r, style.g, style.b);
		if (_format.empty())
			_format = format;
		_ftext += format;
	}
	_ftext += Common::U32String(text.substr(pos), encoding);
}

Graphics::MacWidget *TextXtraCastMember::createWidget(Common::Rect &bbox, Channel *channel, SpriteType spriteType) {
	if (!bbox.width() || !bbox.height())
		return nullptr;

	Graphics::MacFont macFont(1, 12);
	Graphics::MacText *widget = new Graphics::MacText(g_director->getCurrentWindow()->getMacWindow(),
			bbox.left, bbox.top, bbox.width(), bbox.height(), g_director->_wm, _ftext, &macFont,
			g_director->getColorBlack(), g_director->transformColorRGB(_bgR, _bgG, _bgB), _initialRect.width(),
			Graphics::kTextAlignLeft);
	widget->draw();
	return widget;
}

bool TextXtraCastMember::hasField(int field) {
	switch (field) {
	case kTheImage:
	case kTheText:
		return true;
	default:
		break;
	}
	return CastMember::hasField(field);
}

Datum TextXtraCastMember::getField(int field) {
	Datum d;

	switch (field) {
	case kTheCastType:
	case kTheType:
		d = Common::String("text");
		d.type = SYMBOL;
		break;
	case kTheImage:
		d = Datum(new ImageObject(CastMemberID(_castId, _cast->_castLibID)));
		break;
	case kTheText:
		load();
		d = _text.encode(Common::kUtf8);
		break;
	default:
		d = CastMember::getField(field);
		break;
	}

	return d;
}

void TextXtraCastMember::setField(int field, const Datum &d) {
	switch (field) {
	case kTheText:
		// The new text gets the formatting of the first character
		load();
		_text = Common::U32String(d.asString(), Common::kUtf8);
		_ftext = _format + _text;
		_loaded = true;
		clearImage();
		setModified(true);
		return;
	default:
		break;
	}

	CastMember::setField(field, d);
}

Common::String TextXtraCastMember::formatInfo() {
	return Common::String::format("initialRect: %dx%d, text: \"%s\"",
		_initialRect.width(), _initialRect.height(), Common::toPrintable(_text.encode()).c_str());
}

} // End of namespace Director
