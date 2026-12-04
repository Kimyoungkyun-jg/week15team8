#include "EnginePCH.h"
#include "SpotLightActor.h"

ASpotLightActor::ASpotLightActor()
{
    SpotLightComponent = CreateDefaultSubobject<USpotLightComponent>("USpotLightComponent");
	SetupLightRoot(SpotLightComponent, "Engine/Icons/Spot.png");

    // Icon 옆에 붙어서 빛의 방향을 알려주는 기즈모 arrow (로컬 x축)
    ArrowComponent = CreateDefaultSubobject<UStaticMeshComponent>("UArrowComponent");
    ArrowComponent->SetupAttachment(SpotLightComponent);
    ArrowComponent->SetEditorArrow();
}
