// Stands in for a part of PPSSPP that this program is built without.
#pragma once
#include <cstdint>
#include <string>
struct Identifier {
	Identifier() = default;
	explicit Identifier(const std::string &name) : name(name) {}
	std::string name;
};
struct LabelDefinition {
	Identifier name;
	int64_t value;
};
