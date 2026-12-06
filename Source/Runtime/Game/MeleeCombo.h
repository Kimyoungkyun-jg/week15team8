#pragma once

#include "Game/GameTypes.h"

enum class EMeleeMove : uint8
{
	Slash1, Slash2, Slash3, Secondary, Count
};

namespace MeleeCombo
{
	inline constexpr float RecoveryDuration = 0.18f;
	inline constexpr float SecondaryDuration = 0.46f;

	inline constexpr bool IsComboWeapon(EItemId Item)
	{
		return Item == EItemId::Katana || Item == EItemId::Machete;
	}

	inline constexpr bool HasFollowUp(EItemId Item, EMeleeMove Move)
	{
		return IsComboWeapon(Item) && (Move == EMeleeMove::Slash1 ||
			(Item == EItemId::Katana && Move == EMeleeMove::Slash2));
	}

	inline constexpr bool SupportsMove(EItemId Item, EMeleeMove Move)
	{
		if (Item == EItemId::Axe) return Move == EMeleeMove::Slash1 || Move == EMeleeMove::Secondary;
		return IsComboWeapon(Item) && Move < EMeleeMove::Count &&
			(Move != EMeleeMove::Slash3 || Item == EItemId::Katana);
	}

	// 연계하는 클립의 36/48 프레임이 다음 베기의 시작 자세와 일치한다.
	inline constexpr float FollowUpFrameFraction = 0.75f;

	inline constexpr float GetStrikeClipFraction(EItemId Item, EMeleeMove Move)
	{
		return HasFollowUp(Item, Move) ? FollowUpFrameFraction : 1.0f;
	}

	// 각 1인칭 클립에서 칼날이 화면 중앙의 타격 지점을 통과하는 프레임.
	inline constexpr float GetImpactProgress(EItemId Item, EMeleeMove Move)
	{
		float ClipImpact = 0.6f;
		switch (Item)
		{
		case EItemId::Axe:     ClipImpact = 36.0f / 60.0f; break;
		case EItemId::Katana:
			if (Move == EMeleeMove::Slash1) ClipImpact = 19.0f / 48.0f;
			else if (Move == EMeleeMove::Slash2) ClipImpact = 17.0f / 48.0f;
			else ClipImpact = 17.0f / 36.0f;
			break;
		case EItemId::Machete:
			ClipImpact = (Move == EMeleeMove::Slash1) ? 22.0f / 48.0f : 22.0f / 43.0f;
			break;
		default: break;
		}
		return ClipImpact / GetStrikeClipFraction(Item, Move);
	}
}
