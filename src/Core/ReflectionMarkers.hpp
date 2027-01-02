#pragma once
#include "Core/Reflection.hpp"

/*
 * Markers read by BppHeaderTool.exe. The compiler sees nothing.
 * They are function-like macros, so the types BppClass, BppFunction and BppProperty stay usable;
 * include this header after every header that value-initialises those types.
 *
 *   BppClass(Abstract, Category="UI", Tooltip="...")   before class or struct
 *   BppFunction(Category="Scene", Hidden)              before a public method
 *   BppProperty(Min=0, Max=1)                          before a public member variable
 *   BppEnum()                                          before enum or enum class
 *   BppStruct()                                         before a struct that is used as a property
 *
 * A comment placed directly above the marker becomes the tooltip.
 */
#define BppClass(...)
#define BppFunction(...)
#define BppProperty(...)
#define BppEnum(...)
#define BppStruct(...)
