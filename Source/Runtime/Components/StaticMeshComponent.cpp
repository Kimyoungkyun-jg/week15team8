#include "EnginePCH.h"
#include "StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/Material.h"
#include "Render/RenderCommand.h"

#include "Engine/PrimitiveSceneProxy.h"
#include "Engine/World.h"

namespace
{
	// 라이트와 PlayerStart에 쓰던 두 스케일의 중간값을 2배로 키운다.
	const FVector EditorArrowScale(0.65f, 0.65f, 1.2f);
}

// StaticMesh 컴포넌트를 초기화한다.
UStaticMeshComponent::UStaticMeshComponent()
{
	SetCollisionProfile(ECollisionProfile::BlockAllDynamic); // UE StaticMeshComponent.cpp와 같은 기본값
	StaticMesh = UAssetManager::GetAssetByPath<UStaticMesh>("Cube");
}

// StaticMesh 컴포넌트의 소멸을 처리한다.
UStaticMeshComponent::~UStaticMeshComponent()
{
}

// 부모 컴포넌트의 시작 처리를 호출한다.
void UStaticMeshComponent::BeginPlay()
{
	Super::BeginPlay();

	if (IsPhysicsStateCreated() && PhysicsBodyMesh != StaticMesh)
	{
		OnDestroyPhysicsState();
		OnCreatePhysicsState();
	}
}

// 부모 컴포넌트의 프레임 갱신을 호출한다.
void UStaticMeshComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
}

void UStaticMeshComponent::SetEditorArrow()
{
	SetEditorIcon(true);
	SetStaticMesh(UAssetManager::GetAssetByPath<UStaticMesh>("Arrow"));
	SetMaterial(0, UAssetManager::GetAssetByPath<UMaterial>("EditorArrowMaterial"));
	// 메시의 로컬 +Z를 액터의 전방인 +X에 맞춘다.
	SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
	SetRelativeScale3D(EditorArrowScale);
	SetHiddenInGame(true);
	SetHiddenInDetails(true);
	SetCastShadow(false);
	SetReceiveShadow(false);
}

void UStaticMeshComponent::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);

	const FArchive& Ar = Record.GetUnderlyingArchive();
	if (Ar.IsLoading() && !Ar.HasAnyPortFlags(EPropertyPortFlags::PPF_Duplicate) &&
		bEditorIcon && StaticMesh && StaticMesh == UAssetManager::GetAssetByPath<UStaticMesh>("Arrow"))
	{
		// 기존 씬에 저장된 화살표 스케일에도 공통 크기를 적용한다.
		SetRelativeScale3D(EditorArrowScale);
	}
}

void UStaticMeshComponent::OnCreatePhysicsState()
{
	PhysicsBodyMesh = StaticMesh;
	if (bUseComplexAsSimpleCollision && StaticMesh && !bEditorIcon && !BodyInstance.bSimulatePhysics)
	{
		BodyInstance.InitStaticTriangleMeshBody(StaticMesh->GetMeshData(), { GetWorldRotation(), GetWorldLocation(), GetWorldScale3D() }, this, GetWorld()->GetPhysicsScene());
		return;
	}
	Super::OnCreatePhysicsState();
}

void UStaticMeshComponent::SetStaticMesh(UStaticMesh* InStaticMesh)
{
	if (StaticMesh == InStaticMesh)
		return;

	const bool bRecreatePhysics = IsPhysicsStateCreated();
	if (bRecreatePhysics)
		OnDestroyPhysicsState();

	StaticMesh = InStaticMesh;
	ClearOverrideMaterials();
	MarkRenderStateDirty();
	OnTransformDirty(ETeleportType::None);

	if (bRecreatePhysics && ShouldCreatePhysicsState())
		OnCreatePhysicsState();
}

UBodySetup* UStaticMeshComponent::GetBodySetup()
{
	if (!StaticMesh || bEditorIcon)
		return nullptr;

	UBodySetup* Setup = StaticMesh->GetBodySetup();
	if (Setup && BodyInstance.bUseTriangleMesh && !BodyInstance.bSimulatePhysics)
	{
		StaticMesh->EnsureTriangleMesh();
	}
	return Setup;
}

int32 UStaticMeshComponent::GetNumMaterials() const
{
	return StaticMesh ? static_cast<int32>(StaticMesh->GetMeshData().MaterialSlots.Num()) : 0;
}

FString UStaticMeshComponent::GetMaterialSlotName(int32 SlotIndex) const
{
	if (!StaticMesh || SlotIndex < 0 || SlotIndex >= GetNumMaterials())
		return FString();
	return StaticMesh->GetMeshData().MaterialSlots[SlotIndex].Name;
}

UMaterialInterface* UStaticMeshComponent::GetDefaultMaterial(int32 SlotIndex) const
{
	return StaticMesh ? StaticMesh->GetMaterial(static_cast<uint32>(SlotIndex)) : nullptr;
}

FPrimitiveSceneProxy* UStaticMeshComponent::CreateSceneProxy()
{
	return new FStaticMeshSceneProxy(this);
}
