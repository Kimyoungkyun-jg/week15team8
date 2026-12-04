#pragma once

#include "GameFramework/Actor.h"
#include "Components/BillboardComponent.h"
#include "Components/SkySphereComponent.h"
#include "SkySphere.generated.h"

// 레벨에 배치해 그 레벨의 스카이박스 텍스처를 지정한다.
// 한 레벨에 여러 개가 있으면 텍스처가 지정된 첫 번째 것만 쓴다.
UCLASS()
class ASkySphere final : public AActor
{
	GENERATED_BODY()

public:
	ASkySphere();
	virtual ~ASkySphere() override = default;

	ASkySphere(const ASkySphere&) = delete;
	ASkySphere& operator=(const ASkySphere&) = delete;

	USkySphereComponent* GetSkySphereComponent() const { return SkySphereComponent; }
	UBillboardComponent* GetBillboardComponent() const { return BillboardComponent; }

private:
	USkySphereComponent* SkySphereComponent = nullptr;
	UBillboardComponent* BillboardComponent = nullptr;
};
