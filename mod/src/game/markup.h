#pragma once
// Adds our hidden marks and styles to the game's own screen files as the game loads them.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rg {

std::optional<std::string> patchMarkup(std::string_view file, uint8_t games);   // nullopt: not our file, or something in it is not as we know it
// By the path at the end of the file. A table's file of components ends with the same path and is Other: it starts with 0, a screen with 1.
// Rows is a file of components and starts with 0.
enum class MarkupKind : uint8_t { Other, Duo, FiveCard, Dice, Rows };
MarkupKind markupKind(std::string_view file);
std::string_view extraCss();
bool isCommonCss(const char* path);   // the file name after the last slash is exactly TemplateCommon.css, in any letter case

}  // namespace rg
