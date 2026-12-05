
#include "EnginePCH.h"
#include "UI/Image.h"

#include "Asset/AssetManager.h"
#include "Math/MathUtility.h"
#include "Render/Texture2D.h"

#include <algorithm>

void UImage::SetTexturePath(std::string_view InPath)
{
	if (TexturePath == InPath) return;
	TexturePath.assign(InPath);
	ResolveTexture();
}

void UImage::SetHorizontalFill(float Start, float End)
{
	FillStart = FMath::Clamp(Start, 0.0f, 1.0f);
	FillEnd = FMath::Clamp(End, FillStart, 1.0f);
}

void UImage::ResolveTexture()
{
	// UI 텍스처는 밉맵이 필요 없다.
	Texture = TexturePath.empty() ? nullptr : UAssetManager::Get().LoadTexture(TexturePath, false);
}

void UImage::PostEditChangeProperty(const FProperty& Property)
{
	if (Property.Name == "TexturePath")
		ResolveTexture();
}

void UImage::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	if (!IsVisible() || FillStart == FillEnd) return;

	FUIRect Rect = CachedRect;
	if (Texture && bPreserveAspectRatio)
	{
		const float TextureWidth = static_cast<float>(Texture->GetWidth());
		const float TextureHeight = static_cast<float>(Texture->GetHeight());
		if (TextureWidth > 0.0f && TextureHeight > 0.0f)
		{
			const float Scale = std::min(Rect.W / TextureWidth, Rect.H / TextureHeight);
			const float Width = TextureWidth * Scale;
			const float Height = TextureHeight * Scale;
			Rect = { Rect.X + (Rect.W - Width) * 0.5f, Rect.Y + (Rect.H - Height) * 0.5f, Width, Height };
		}
	}

	Rect.X += Rect.W * FillStart;
	Rect.W *= FillEnd - FillStart;

	FLinearColor Color = ColorAndOpacity;
	Color.A *= ParentOpacity * RenderOpacity;
	if (Texture) DrawList.AddImage(Rect, Texture, Color, FillStart, FillEnd);
	else DrawList.AddRect(Rect, Color);
}
