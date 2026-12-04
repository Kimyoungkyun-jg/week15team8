#pragma once

#include "SceneComponent.h"
#include "Render/Texture2D.h"
#include "SkySphereComponent.generated.h"

// 레벨의 스카이박스로 쓸 등장방형(equirectangular) 파노라마 텍스처를 담는다.
// 텍스처가 비어 있으면 엔진 기본 스카이(EngineResources/SkySphere/Sky.hdr)를 그린다.
UCLASS()
class USkySphereComponent final : public USceneComponent
{
	GENERATED_BODY()

public:
	USkySphereComponent() = default;
	~USkySphereComponent() override = default;

	UTexture2D* GetSkyTexture() const { return SkyTexture; }
	void SetSkyTexture(UTexture2D* InTexture) { SkyTexture = InTexture; }

private:
	UPROPERTY(EditAnywhere)
	UTexture2D* SkyTexture = nullptr;
};
