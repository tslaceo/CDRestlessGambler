#pragma once
// The class of a game object by the name that the compiler left next to its table of virtual functions (RTTI).
#include <unordered_map>

#include "game/image.h"
#include "table/reader.h"

namespace rg {

class RttiNames : public ClassNames {
public:
    explicit RttiNames(Image exe);
    std::string_view of(const void* object) const override;   // ".?AVName@...", or "" if there is no such name

private:
    const uint8_t* inside(const void* at, size_t size) const;   // null: not in a readable part of the exe
    std::string_view read(const void* functions) const;

    Image exe_;
    mutable std::unordered_map<const void*, std::string_view> known_;   // by the table of virtual functions
};

}  // namespace rg
