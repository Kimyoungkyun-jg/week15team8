#include "EnginePCH.h"
#include "UI/EditableTextBox.h"
#include "Asset/AssetManager.h"
#include "Text/Font.h"

UEditableTextBox::UEditableTextBox() { ResolveFont(); }

void UEditableTextBox::ResolveFont()
{
	Font = FontPath.empty() ? UAssetManager::GetDefaultFont() : UAssetManager::GetAssetByPath<UFont>(FontPath);
}

void UEditableTextBox::OnLoaded() { ResolveFont(); }

void UEditableTextBox::PostEditChangeProperty(const FProperty& Property)
{
	if (Property.Name == "FontPath") ResolveFont();
}

bool UEditableTextBox::OnKeyDown(int32 Key)
{
	if (Key == VK_BACK)
	{
		if (!Text.empty())
		{
			size_t Start = Text.size() - 1;
			while (Start > 0 && (static_cast<unsigned char>(Text[Start]) & 0xC0) == 0x80) --Start;
			Text.erase(Start);
		}
		return true;
	}
	if (Key == VK_RETURN)
	{
		if (OnCommitted) OnCommitted(Text);
		return true;
	}
	return true;
}

void UEditableTextBox::OnTextInput(const FString& Input)
{
	int32 Count = 0;
	for (unsigned char Byte : Text) if ((Byte & 0xC0) != 0x80) ++Count;
	for (size_t Index = 0; Index < Input.size() && Count < MaxCharacters;)
	{
		const unsigned char Lead = static_cast<unsigned char>(Input[Index]);
		const size_t Length = Lead < 0x80 ? 1 : Lead < 0xE0 ? 2 : Lead < 0xF0 ? 3 : 4;
		if (Index + Length > Input.size()) break;
		if (!bDigitsOnly || (Length == 1 && Lead >= '0' && Lead <= '9'))
		{
			Text.append(Input, Index, Length);
			++Count;
		}
		Index += Length;
	}
}

void UEditableTextBox::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	if (!IsVisible()) return;
	DrawList.AddRect(CachedRect, FLinearColor(0.055f, 0.075f, 0.09f, 0.93f * ParentOpacity));
	if (!Font) return;
	FUIRect TextRect = CachedRect;
	TextRect.X += 14.0f * CachedScale;
	TextRect.W -= 28.0f * CachedScale;
	const FString Shown = Text.empty() ? Placeholder : Text + (bFocused ? "_" : "");
	const FLinearColor Color = Text.empty()
		? FLinearColor(0.53f, 0.58f, 0.61f, ParentOpacity)
		: FLinearColor(0.94f, 0.96f, 0.96f, ParentOpacity);
	DrawList.AddText(TextRect, Shown, *Font, 26.0f * CachedScale, Color, 0);
}
