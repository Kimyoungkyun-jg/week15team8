#pragma once

#include "Core/Types.h"
#include <array>

enum class EEscapeAugment : int32
{
	None = 0,
	SpecialForces = 1,
	GlassCannon = 2,
	HumanShield,
	HealingFactor,
	StrongStrong,
	AmmoSupply,
	DoubleJump,
	SelfRevive,
	ShotgunSupply,
	AssaultRifleSupply,
	SniperRifleSupply,
	SMGSupply,
	AndThenThereWereNone,
	GlassKnife,
	BetterLuckNextTime,
	Doomguy,
	JohnWick,
	Mercy,
	Genji,
	Count,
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
const char* GetEscapeAugmentName(EEscapeAugment Augment);
