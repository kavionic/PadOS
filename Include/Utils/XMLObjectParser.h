// This file is part of PadOS.
//
// Copyright (c) 2020 Kurt Skauen
//
// SPDX-License-Identifier: Apache-2.0
///////////////////////////////////////////////////////////////////////////////
// Created: 17.06.2020 23:45:32

#pragma once

#include <map>
#include <string.h>

#include <pugixml.hpp>

#include <Utils/String.h>

#include "Ptr/Ptr.h"

struct PColor;
class PColorTransform;
class PLayoutNode;
class PPoint;
class PRect;

enum class PViewHitMode : uint8_t;
enum class PAlignment : uint8_t;
enum class POrientation : uint8_t;
enum class PScrollBarMode : uint8_t;
enum class PKeyCodes : uint16_t;


namespace p_xml_object_parser
{

bool parse(const char* text, int& value);
bool parse(const char* text, int32_t& value);
bool parse(const char* text, uint32_t& value);
bool parse(const char* text, int64_t& value);
bool parse(const char* text, uint64_t& value);
bool parse(const char* text, float& value);
bool parse(const char* text, double& value);
bool parse(const char* text, bool& value);

bool parse(const char* text, PString& value);
// Colors use #RRGGBB notation.
bool parse(const char* text, PColor& value);
// ColorTransform(m00, m01, m02, offsetR, ...) uses twelve row-major
// coefficients with normalized offsets. Only finite coefficients are accepted.
bool parse(const char* text, PColorTransform& value);
bool parse(const char* text, PPoint& value);
bool parse(const char* text, PRect& value);
bool parse(const char* text, Ptr<PLayoutNode>& value);
bool parse(const char* text, PViewHitMode& value);
bool parse(const char* text, PAlignment& value);
bool parse(const char* text, POrientation& value);
bool parse(const char* text, PScrollBarMode& value);
bool parse(const char* text, PKeyCodes& value);


template<typename T>
bool parse_flags(const char* text, const std::map<PString, T>& flagDefinitions, T& value)
{
    T flags{};
    const char* start = text;

    for (;;)
    {
        while (*start != '\0' && (*start == '|' || isspace(*start))) ++start;
        if (*start == '\0') break;
        const char* end = strchr(start, '|');
        if (end == nullptr) end = start + strlen(start);
        while (isspace(end[-1])) --end;

        auto i = flagDefinitions.find(PString(start, end));
        if (i != flagDefinitions.end()) {
            flags |= i->second;
        }
        start = end;
    }
    value = flags;
    return true;
}

template<typename T>
T parse_attribute(const pugi::xml_node& xmlNode, const char* name, const T& defaultValue)
{
    pugi::xml_attribute attribute = xmlNode.attribute(name);
    if (!attribute.empty())
    {
        T value;
        if (parse(attribute.value(), value)) {
            return value;
        }
    }
    return defaultValue;
}

template<typename T>
T parse_flags_attribute(const pugi::xml_node& xmlNode, const std::map<PString, T>& flagDefinitions, const char* name, const T& defaultValue)
{
    pugi::xml_attribute attribute = xmlNode.attribute(name);
    if (!attribute.empty())
    {
        T value;
        if (parse_flags(attribute.value(), flagDefinitions, value)) {
            return value;
        }
    }
    return defaultValue;
}

} // namespace xml_object_parser
