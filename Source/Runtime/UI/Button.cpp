
#include "EnginePCH.h"
#include "UI/Button.h"

FVector2 UButton::GetDesiredSize() const
{
	if (ContentPaddingX <= 0.0f && ContentPaddingY <= 0.0f)
		return Super::GetDesiredSize();

	FVector2 ContentSize;
	for (const UWidget* Child : Children)
	{
		if (Child->IsCollapsed()) continue;
		const FVector2 Size = Child->GetDesiredSize();
		ContentSize.X = FMath::Max(ContentSize.X, Size.X);
		ContentSize.Y = FMath::Max(ContentSize.Y, Size.Y);
	}
	return ContentSize + FVector2(ContentPaddingX, ContentPaddingY) * 2.0f;
}

void UButton::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	if (!IsVisible()) return;
	FLinearColor Color = bPressed ? PressedColor : (bHovered ? HoveredColor : NormalColor);
	Color.A *= ParentOpacity * RenderOpacity;
	if (Color.A > 0.0f)
		DrawList.AddRoundedRect(CachedRect, CornerRadius * CachedScale, Color);
	Super::Paint(DrawList, ParentOpacity);   // 라벨
}
