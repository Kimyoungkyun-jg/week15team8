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
	PushAway,        // 저리가!: 밀치기 쿨타임 50% 감소
	QuickReflexes,   // 순발력: 샷건 장전 도중 한 발이라도 들어갔으면 바로 쏠 수 있다
	BigMagazine,     // 큰 탄알집: 탄창 용량 1.5배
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
