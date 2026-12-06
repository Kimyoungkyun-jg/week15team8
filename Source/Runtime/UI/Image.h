#pragma once

#include "UI/Widget.h"
#include <string_view>
#include "Image.generated.h"

class UTexture2D;

// 텍스처가 없으면 단색 판으로 그린다 (점수판 배경에 사용).
UCLASS()
class UImage : public UWidget
{
	GENERATED_BODY()


public:
	void SetTexturePath(std::string_view InPath);
	// 배치 크기는 유지하고, 원본 이미지의 가로 구간(0~1)만 표시한다.
	void SetHorizontalFill(float Start, float End);

	virtual void Paint(FUIDrawList& DrawList, float ParentOpacity) const override;
	virtual void PostEditChangeProperty(const FProperty& Property) override;
	virtual void OnLoaded() override { ResolveTexture(); }

	UPROPERTY(EditAnywhere)
	FString TexturePath;
	UPROPERTY(EditAnywhere)
	FLinearColor ColorAndOpacity = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
	UPROPERTY(EditAnywhere)
	bool bPreserveAspectRatio = false;

protected:
	UTexture2D* GetTexture() const { return Texture; }

private:
	void ResolveTexture();

	UTexture2D* Texture = nullptr;
	float FillStart = 0.0f;
	float FillEnd = 1.0f;
};
