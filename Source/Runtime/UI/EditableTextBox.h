#pragma once

#include "UI/Widget.h"
#include <functional>
#include "EditableTextBox.generated.h"

class UFont;

UCLASS()
class UEditableTextBox : public UWidget
{
	GENERATED_BODY()
public:
	UEditableTextBox();
	void SetText(const FString& InText) { Text = InText; }
	const FString& GetText() const { return Text; }
	bool WantsKeyboardFocus() const override { return true; }
	void OnFocusChanged(bool bInFocused) override { bFocused = bInFocused; }
	bool OnMouseButtonDown() override { return true; }
	bool OnKeyDown(int32 Key) override;
	void OnTextInput(const FString& Input) override;
	void Paint(FUIDrawList& DrawList, float ParentOpacity) const override;
	void OnLoaded() override;
	void PostEditChangeProperty(const FProperty& Property) override;
	std::function<void(const FString&)> OnCommitted;

	UPROPERTY(EditAnywhere)
	FString Text;
	UPROPERTY(EditAnywhere)
	FString Placeholder;
	UPROPERTY(EditAnywhere)
	FString FontPath = "Engine/Fonts/Pretendard.json";
	UPROPERTY(EditAnywhere)
	int32 MaxCharacters = 24;
	UPROPERTY(EditAnywhere)
	bool bDigitsOnly = false;

private:
	void ResolveFont();
	UFont* Font = nullptr;
	bool bFocused = false;
};
