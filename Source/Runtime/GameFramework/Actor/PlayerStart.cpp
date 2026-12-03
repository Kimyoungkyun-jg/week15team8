#include "EnginePCH.h"
#include "GameFramework/Actor/PlayerStart.h"
#include "Components/CapsuleComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/Material.h"

APlayerStart::APlayerStart()
{
	SetActorEnableCollision(false);
	CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>("CapsuleComponent");
	SetRootComponent(CapsuleComponent);
	CapsuleComponent->CapsuleRadius = 0.5f;
	CapsuleComponent->CapsuleHalfHeight = 1.0f;
	CapsuleComponent->ShapeColor = FColor(80, 190, 255, 255);
	CapsuleComponent->bGenerateOverlapEvents = false;

	BillboardComponent = CreateDefaultSubobject<UBillboardComponent>("BillboardComponent");
	BillboardComponent->SetupAttachment(CapsuleComponent);
	BillboardComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 1.25f));
	BillboardComponent->SetEditorIcon(true);
	BillboardComponent->SetIconSize(1.5f);
	BillboardComponent->SetHiddenInGame(true);
	BillboardComponent->bCastShadow = false;
	BillboardComponent->bReceiveShadow = false;

	UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("BillboardMaterial");
	UTexture2D* Icon = UAssetManager::Get().LoadTexture("Engine/Icons/PlayerStart.png");
	if (Base && Icon)
	{
		UMaterial* IconMaterial = UMaterial::CreateInstance(Base);
		if (IconMaterial)
		{
			IconMaterial->Textures[0] = Icon;
			BillboardComponent->SetMaterial(0, IconMaterial);
		}
	}

	ArrowComponent = CreateDefaultSubobject<UStaticMeshComponent>("ForwardArrowComponent");
	ArrowComponent->SetupAttachment(CapsuleComponent);
	ArrowComponent->SetEditorArrow();
}

void APlayerStart::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);

	const FArchive& Ar = Record.GetUnderlyingArchive();
	if (Ar.IsLoading() && !Ar.HasAnyPortFlags(EPropertyPortFlags::PPF_Duplicate))
	{
		// 기존 씬의 선택 전용 표시 설정을 해제한다.
		CapsuleComponent->bDrawOnlyIfSelected = false;
	}
}
