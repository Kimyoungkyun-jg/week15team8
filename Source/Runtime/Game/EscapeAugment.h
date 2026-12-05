#pragma once

#include "Core/Types.h"
#include <array>

enum class EEscapeAugment : int32
{
	None = 0,
	SpecialForces = 1,
	GlassCannon = 2,
};

enum class EEscapeAugmentAction : int32
{
	Select,
	Reroll,
	Cancel,
};

inline constexpr int32 EscapeAugmentOfferSize = 3;
inline constexpr int32 EscapeAugmentRerollAvailable = 1 << EscapeAugmentOfferSize;
using FEscapeAugmentCards = std::array<EEscapeAugment, EscapeAugmentOfferSize>;

const char* GetEscapeAugmentKey(EEscapeAugment Augment);
