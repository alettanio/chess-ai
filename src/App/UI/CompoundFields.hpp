#pragma once
#include "App/UI/PropertyRows.hpp"
#include "Core/Reflection.hpp"

/** @brief "MoveSpeed" and "bCanJump" become "Move Speed" and "Can Jump". */
std::string ReadableName(const std::string& name);
/** @brief Text of a BppValue as JSON, and back. Names of assets and objects are plain text. */
FJson CompoundToJson(const BppTypeNode& node, const std::string& text);
std::string CompoundToText(const FJson& json);
/** @brief Changes when rows have to be made again, because a list has another length. */
std::string CompoundShape(const BppTypeNode& node, const FJson& json, int depth = 0);
/** @brief Add rows for a list, map, struct, vector, color, asset or object of the level. */
void AddCompoundFields(std::vector<FPropertyField>& fields, const BppProperty& property, std::function<FJson()> get, std::function<void(FJson)> set);
