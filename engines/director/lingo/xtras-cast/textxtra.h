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

#ifndef DIRECTOR_LINGO_XTRAS_CAST_TEXTXTRA_H
#define DIRECTOR_LINGO_XTRAS_CAST_TEXTXTRA_H

#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/ustr.h"

#include "director/castmember/castmember.h"

namespace Director {

class XtraCastMember;

namespace TextXtra {

struct XMEDStyle {
	Common::String fontName;
	uint16 fontSize = 12;
	bool bold = false;
	uint16 r = 0, g = 0, b = 0;
};

struct XMEDRun {
	uint32 offset;
	uint32 style;
};

struct XMEDInfo {
	bool windows = false;
	byte bgR = 0xff, bgG = 0xff, bgB = 0xff;
	Common::Array<XMEDStyle> styles;
	Common::Array<XMEDRun> runs;
};

CastMember *createCastMember(Cast *cast, uint16 castId, XtraCastMember *xtra);
bool decodeXMED(const Common::Array<byte> &data, Common::String &text);
void decodeXMEDStyles(const Common::Array<byte> &data, XMEDInfo &info);
bool parseXtraData(const Common::Array<byte> &data, Common::Rect &rect);

} // End of namespace TextXtra

// "Text" Asset Xtra cast member (D7+), display-only in the Projector.
// Successor of the RTE rich text pipeline: both serialize Hermes-Paige
// documents (https://github.com/nmatavka/Hermes-Paige), RTE as binary
// chunks, this one as an ASCII-hex encoded 'XMED' child resource.
class TextXtraCastMember : public CastMember {
public:
	TextXtraCastMember(Cast *cast, uint16 castId, XtraCastMember &source);
	TextXtraCastMember(Cast *cast, uint16 castId, TextXtraCastMember &source);
	~TextXtraCastMember() override;

	CastMember *duplicate(Cast *cast, uint16 castId) override { return (CastMember *)(new TextXtraCastMember(cast, castId, *this)); }

	void load() override;

	Graphics::MacWidget *createWidget(Common::Rect &bbox, Channel *channel, SpriteType spriteType) override;

	bool hasField(int field) override;
	Datum getField(int field) override;
	void setField(int field, const Datum &value) override;

	Common::String formatInfo() override;

	const Graphics::Surface *getImage();

	Common::U32String _text;

private:
	void applyStyles(const Common::String &text, const TextXtra::XMEDInfo &info);

	void clearImage();

	Common::U32String _ftext;	// Text with formatting codes
	Common::U32String _format;	// Formatting code of the first run
	Graphics::Surface *_image = nullptr;	// Rendered text, for "the image"
	byte _bgR = 0xff, _bgG = 0xff, _bgB = 0xff;
};

} // End of namespace Director

#endif
