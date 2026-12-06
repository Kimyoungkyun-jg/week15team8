#pragma once

#include "PointLightComponent.h"
#include "SpotLightComponent.generated.h"

class FLineBatcher;

UCLASS()
class USpotLightComponent : public UPointLightComponent
{
	GENERATED_BODY()


public:
	USpotLightComponent() = default;
	virtual ~USpotLightComponent() override = default;

	virtual FLightSceneProxy* CreateSceneProxy() const override;

	void DrawDebug(FLineBatcher* LineBatcher) const override;
	ELightType GetLightType() const override { return ELightType::Spot; }

	float GetInnerConeAngle() const { return InnerConeAngle; }
	void SetInnerConeAngle(float InAngle) { InnerConeAngle = InAngle; }

	float GetOuterConeAngle() const { return OuterConeAngle; }
	void SetOuterConeAngle(float InAngle) { OuterConeAngle = InAngle; }

	float GetDistanceFalloffScale() const { return DistanceFalloffScale; }
	void SetDistanceFalloffScale(float InScale) { DistanceFalloffScale = std::max(InScale, 0.0f); }

private:
	// 원뿔 중심축 기준 반각(도). 
	UPROPERTY(EditAnywhere)
	float InnerConeAngle = 15.0f;
	UPROPERTY(EditAnywhere)
	float OuterConeAngle = 30.0f;

	// 1은 기본 거리 감쇠다. 값을 낮추면 멀리까지 밝기를 더 유지한다.
	UPROPERTY(EditAnywhere)
	float DistanceFalloffScale = 1.0f;
};
