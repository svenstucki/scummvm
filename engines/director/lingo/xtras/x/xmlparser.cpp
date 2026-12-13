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

#include "common/ustr.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xtras/x/xmlparser.h"

/**************************************************
 *
 * USED IN:
 * TKKG 7
 *
 **************************************************/

/*
-- xtra XmlParser
new object me
-- XmlParser Xtra --
parseString object me, string data -- parses the buffer
parseURL object me, string url, * -- parses the specified url
doneParsing object me -- returns true if it's done parsing a URL
ignoreWhitespace object me, int ignore -- toggles whether to ignore whitespace
getError object me -- returns the error string (if any) generated when parsing
makeList object me -- make a lingo list based on the XML document
 */

namespace Director {

const char *XmlParserXtra::xlibName = "XmlParser";
const XlibFileDesc XmlParserXtra::fileNames[] = {
	{ "xmlparser", nullptr },
	{ nullptr, nullptr },
};

static MethodProto xlibMethods[] = {
	{ "new", XmlParserXtra::m_new, 0, 0, 500 },
	{ "parseString", XmlParserXtra::m_parseString, 1, 1, 500 },
	{ "parseURL", XmlParserXtra::m_parseURL, -1, 0, 500 },
	{ "doneParsing", XmlParserXtra::m_doneParsing, 0, 0, 500 },
	{ "ignoreWhitespace", XmlParserXtra::m_ignoreWhitespace, 1, 1, 500 },
	{ "getError", XmlParserXtra::m_getError, 0, 0, 500 },
	{ "makeList", XmlParserXtra::m_makeList, 0, 0, 500 },

	{ nullptr, nullptr, 0, 0, 0 }
};

static BuiltinProto xlibBuiltins[] = {

	{ nullptr, nullptr, 0, 0, 0, VOIDSYM }
};

XmlParserXtraObject::XmlParserXtraObject(ObjectType ObjectType) : Object<XmlParserXtraObject>("XmlParser") {
	_objType = ObjectType;
	reset();
}

XmlParserXtraObject::XmlParserXtraObject(const XmlParserXtraObject &obj) : Object<XmlParserXtraObject>(obj) {
	reset();
}

void XmlParserXtraObject::reset() {
	_nodeType = "element";
	_nodeName = "ROOT OF XML DOCUMENT";
	_text.clear();
	_error.clear();
	_attributes = Datum();
	_attributes.type = PARRAY;
	_attributes.u.parr = new PArray;
	_children = Datum();
	_children.type = ARRAY;
	_children.u.farr = new FArray;
}

bool XmlParserXtraObject::hasProp(const Common::String &propName) {
	return propName.equalsIgnoreCase("name") || propName.equalsIgnoreCase("type") ||
		propName.equalsIgnoreCase("text") || propName.equalsIgnoreCase("child") ||
		propName.equalsIgnoreCase("attributeName") || propName.equalsIgnoreCase("attributeValue");
}

Datum XmlParserXtraObject::getProp(const Common::String &propName) {
	if (propName.equalsIgnoreCase("name"))
		return _nodeType == "text" ? Datum() : Datum(_nodeName);
	if (propName.equalsIgnoreCase("type")) {
		Datum d(_nodeType);
		d.type = SYMBOL;
		return d;
	}
	if (propName.equalsIgnoreCase("text"))
		return _nodeType == "element" ? Datum() : Datum(_text);
	if (propName.equalsIgnoreCase("child"))
		return _children;
	if (propName.equalsIgnoreCase("attributeValue"))
		return _attributes;
	if (propName.equalsIgnoreCase("attributeName")) {
		Datum d;
		d.type = ARRAY;
		d.u.farr = new FArray;
		for (auto &it : _attributes.u.parr->arr)
			d.u.farr->arr.push_back(it.p);
		return d;
	}
	warning("XmlParserXtra::getProp: unknown property '%s'", propName.c_str());
	return Datum();
}

static bool isSpace(char c) {
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static Common::String decodeEntities(const Common::String &str) {
	Common::String res;
	for (uint i = 0; i < str.size(); i++) {
		uint32 end = (str[i] == '&') ? str.find(';', i) : Common::String::npos;
		if (end == Common::String::npos) {
			res += str[i];
			continue;
		}
		Common::String name = str.substr(i + 1, end - i - 1);
		if (name == "amp")
			res += '&';
		else if (name == "lt")
			res += '<';
		else if (name == "gt")
			res += '>';
		else if (name == "quot")
			res += '"';
		else if (name == "apos")
			res += '\'';
		else if (name.hasPrefix("#x"))
			res += Common::U32String((Common::u32char_type_t)strtoul(name.c_str() + 2, nullptr, 16)).encode();
		else if (name.hasPrefix("#"))
			res += Common::U32String((Common::u32char_type_t)strtoul(name.c_str() + 1, nullptr, 10)).encode();
		else
			res += str.substr(i, end - i + 1);
		i = end;
	}
	return res;
}

void XmlParserXtraObject::parse(const Common::String &text) {
	reset();

	Common::Array<XmlParserXtraObject *> stack;
	stack.push_back(this);

	auto addNode = [&stack, this](const char *type, const Common::String &name, const Common::String &content) {
		XmlParserXtraObject *node = new XmlParserXtraObject(_objType);
		node->_nodeType = type;
		node->_nodeName = name;
		node->_text = content;
		stack.back()->_children.u.farr->arr.push_back(Datum(node));
		return node;
	};

	const uint size = text.size();
	uint pos = 0;

	while (pos < size && _error.empty()) {
		if (text[pos] != '<') {
			uint end = MIN<uint>(text.find('<', pos), size);
			Common::String content = text.substr(pos, end - pos);
			bool blank = true;
			for (auto &c : content)
				blank = blank && isSpace(c);

			if (stack.size() == 1) {
				if (!blank)
					_error = "syntax error";
			} else if (!blank || !_ignoreWhitespace) {
				addNode("text", "", decodeEntities(content));
			}
			pos = end;
			continue;
		}

		Common::String rest = text.substr(pos, 9);
		bool comment = rest.hasPrefix("<!--");
		bool cdata = rest == "<![CDATA[";
		if (comment || cdata) {
			uint start = pos + (comment ? 4 : 9);
			uint32 end = text.find(comment ? "-->" : "]]>", start);
			if (end == Common::String::npos) {
				_error = comment ? "unclosed token" : "unclosed CDATA section";
				break;
			}
			if (cdata)
				addNode("text", "", text.substr(start, end - start));
			pos = end + 3;
			continue;
		}

		// Find the end of the tag, skipping quoted attribute values
		uint end = pos + 1;
		char quote = 0;
		for (; end < size && (quote || text[end] != '>'); end++) {
			if (quote)
				quote = (text[end] == quote) ? 0 : quote;
			else if (text[end] == '"' || text[end] == '\'')
				quote = text[end];
		}
		if (end >= size) {
			_error = "unclosed token";
			break;
		}

		Common::String tag = text.substr(pos + 1, end - pos - 1);
		pos = end + 1;

		if (tag.hasPrefix("!"))
			continue; // DOCTYPE

		if (tag.hasPrefix("?")) {
			uint i = 1;
			while (i < tag.size() && !isSpace(tag[i]) && tag[i] != '?')
				i++;
			Common::String name = tag.substr(1, i - 1);
			if (name != "xml") {
				Common::String content = tag.substr(i, tag.size() - i - (tag.hasSuffix("?") ? 1 : 0));
				content.trim();
				addNode("procInst", name, content);
			}
			continue;
		}

		if (tag.hasPrefix("/")) {
			Common::String name = tag.substr(1);
			name.trim();
			if (stack.size() < 2 || name != stack.back()->_nodeName)
				_error = "mismatched tag";
			else
				stack.pop_back();
			continue;
		}

		bool empty = tag.hasSuffix("/");
		if (empty)
			tag.deleteLastChar();

		uint i = 0;
		while (i < tag.size() && !isSpace(tag[i]))
			i++;
		if (!i) {
			_error = "not well-formed";
			break;
		}
		if (stack.size() == 1 && !_children.u.farr->arr.empty()) {
			bool hasRoot = false;
			for (auto &it : _children.u.farr->arr)
				hasRoot = hasRoot || ((XmlParserXtraObject *)it.u.obj)->_nodeType == "element";
			if (hasRoot) {
				_error = "junk after document element";
				break;
			}
		}
		XmlParserXtraObject *node = addNode("element", tag.substr(0, i), "");

		while (true) {
			while (i < tag.size() && isSpace(tag[i]))
				i++;
			if (i >= tag.size())
				break;
			uint start = i;
			while (i < tag.size() && !isSpace(tag[i]) && tag[i] != '=')
				i++;
			Common::String name = tag.substr(start, i - start);
			while (i < tag.size() && (isSpace(tag[i]) || tag[i] == '='))
				i++;
			uint32 close = (i < tag.size() && (tag[i] == '"' || tag[i] == '\'')) ? tag.find(tag[i], i + 1) : Common::String::npos;
			if (close == Common::String::npos) {
				_error = "not well-formed";
				break;
			}
			PCell cell(Datum(name), Datum(decodeEntities(tag.substr(i + 1, close - i - 1))));
			node->_attributes.u.parr->arr.push_back(cell);
			i = close + 1;
		}

		if (!empty)
			stack.push_back(node);
	}

	if (_error.empty()) {
		if (stack.size() > 1)
			_error = "unclosed token";
		else if (_children.u.farr->arr.empty())
			_error = "no element found";
	}
	if (!_error.empty()) {
		uint line = 1;
		for (uint i = 0; i < pos && i < size; i++)
			line += (text[i] == '\r' && (i + 1 >= size || text[i + 1] != '\n')) || text[i] == '\n';
		_error = Common::String::format("%s at line %d", _error.c_str(), line);
		warning("XmlParserXtra: %s", _error.c_str());
	}
}

void XmlParserXtra::open(ObjectType type, const Common::Path &path) {
	XmlParserXtraObject::initMethods(xlibMethods);
	XmlParserXtraObject *xobj = new XmlParserXtraObject(type);
	if (type == kXtraObj) {
		g_lingo->_openXtras.push_back(xlibName);
		g_lingo->_openXtraObjects.push_back(xobj);
	}
	g_lingo->exposeXObject(xlibName, xobj);
	g_lingo->initBuiltIns(xlibBuiltins);
}

void XmlParserXtra::close(ObjectType type) {
	XmlParserXtraObject::cleanupMethods();
	g_lingo->_globalvars[xlibName] = Datum();

}

void XmlParserXtra::m_new(int nargs) {
	ARGNUMCHECK(0);
	g_lingo->push(g_lingo->_state->me);
}

void XmlParserXtra::m_parseString(int nargs) {
	ARGNUMCHECK(1);
	XmlParserXtraObject *me = (XmlParserXtraObject *)g_lingo->_state->me.u.obj;
	me->parse(g_lingo->pop().asString());
	m_getError(0);
}

XOBJSTUB(XmlParserXtra::m_parseURL, 0)

void XmlParserXtra::m_doneParsing(int nargs) {
	ARGNUMCHECK(0);
	g_lingo->push(1); // parseString() is synchronous
}

void XmlParserXtra::m_ignoreWhitespace(int nargs) {
	ARGNUMCHECK(1);
	XmlParserXtraObject *me = (XmlParserXtraObject *)g_lingo->_state->me.u.obj;
	me->_ignoreWhitespace = g_lingo->pop().asInt() != 0;
	g_lingo->pushVoid();
}

void XmlParserXtra::m_getError(int nargs) {
	ARGNUMCHECK(0);
	XmlParserXtraObject *me = (XmlParserXtraObject *)g_lingo->_state->me.u.obj;
	g_lingo->push(me->_error.empty() ? Datum() : Datum(me->_error));
}

XOBJSTUB(XmlParserXtra::m_makeList, 0)

}
