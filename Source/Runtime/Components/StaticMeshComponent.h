#pragma once

#include "MeshComponent.h"
#include "StaticMeshComponent.generated.h"

UCLASS()
class UStaticMeshComponent : public UMeshComponent
{
	GENERATED_BODY()

public:
	UStaticMeshComponent();
	virtual ~UStaticMeshComponent();

	virtual void BeginPlay();
	virtual void TickComponent(float DeltaTime);
	void Serialize(FStructuredArchive::FRecord Record) override;

	virtual const FStaticMeshData* GetMeshData() const override { return StaticMesh ? &StaticMesh->GetMeshData() : nullptr; }

	// 메시가 바뀌면 슬롯 구성이 달라지므로 덮어쓰기를 비운다
	void SetStaticMesh(UStaticMesh* InStaticMesh);
	UStaticMesh* GetStaticMesh() const { return StaticMesh; }
	virtual UStaticMesh* GetRenderMesh() const override { return StaticMesh; }

	// 에디터 아이콘(라이트 화살표 등)은 게임 충돌에 참여하지 않는다
	virtual UBodySetup* GetBodySetup() override;

	virtual int32 GetNumMaterials() const override;
	virtual FString GetMaterialSlotName(int32 SlotIndex) const override;
	virtual UMaterialInterface* GetDefaultMaterial(int32 SlotIndex) const override;

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;

	bool IsEditorIcon() const { return bEditorIcon; }

	void SetEditorIcon(bool IsEditorIcon) { bEditorIcon = IsEditorIcon; }
	void SetEditorArrow();
	UPROPERTY(EditAnywhere)
	bool bUseComplexAsSimpleCollision = false;

	UPROPERTY(EditAnywhere)
	bool bCanEverAffectNavigation = true;

	// navmesh를 깎는 메시인가. UE UPrimitiveComponent::IsNavigationRelevant처럼
	// 충돌이 켜져 있고 Pawn을 막는 메시만 길을 막는다. 몸이 통과하는 메시(픽업 등)는 navmesh에 넣지 않는다
	bool IsNavigationRelevant() const
	{
		if (!bCanEverAffectNavigation) return false;
		const ECollisionEnabled Collision = GetCollisionEnabled();
		return Collision != ECollisionEnabled::NoCollision &&
			GetCollisionResponseToChannel(ECollisionChannel::Pawn) == ECollisionResponse::Block;
	}

protected:
	virtual void OnCreatePhysicsState() override;

private:
	UPROPERTY(EditAnywhere)
	UStaticMesh* StaticMesh = nullptr;

	// 조명 Icon Debug arrow용
	bool bEditorIcon = false;

	UStaticMesh* PhysicsBodyMesh = nullptr;\
};
