#include "EnginePCH.h"
#include "Game/ZombieCrowdComponent.h"
#include "Asset/AssetManager.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "Engine/Scene.h"
#include "Render/Mesh.h"
#include "Render/SkeletalMesh.h"
#include "Render/RenderCommand.h"
#include "Render/SkeletalMeshObject.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimDataModel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace
{
	constexpr int32 CrowdPoseCount = 8;
	UStaticMesh* BuildCrowdMesh(int32 PoseIndex)
	{
		const FString Key = "Runtime/ZombieCrowdPose" + std::to_string(PoseIndex);
		if (auto* Cached = Cast<UStaticMesh>(UAssetManager::FindLoadedAsset(Key))) return Cached;
		USkeletalMesh* Source = UAssetManager::GetAssetByPath<USkeletalMesh>(
			"FBX/Infected_Common/Infected_Common.fbx.bin");
		if (!Source) Source = UAssetManager::GetAssetByPath<USkeletalMesh>(
			"Models/Zombie/SK_Zombie Idle_mixamorig_Hips.fbx.bin");
		if (!Source || Source->GetRenderData().LODRenderData.IsEmpty()) return nullptr;
		const FSkeletalMeshLODRenderData& LOD = Source->GetRenderData().LODRenderData[0];
		if (LOD.BindVertices.IsEmpty() || LOD.Indices.IsEmpty()) return nullptr;
		TArray<FVertex> Vertices = LOD.BindVertices;
		if (UAnimSequence* Walk = UAssetManager::LoadAnimSequence(
			"FBX/Infected_Common/Infected_Common_Skeleton_Walk.anim.bin"))
		{
			if (const UAnimDataModel* Model = Walk->GetDataModel(); Model && !Source->GetRefSkeleton().IsEmpty())
			{
				FCompactPose Pose;
				Walk->GetAnimationPose(Model->GetPlayLength() * (PoseIndex / static_cast<float>(CrowdPoseCount)),
					Pose, Source->GetRefSkeleton(), false);
				if (Pose.GetNumBones() == Source->GetNumBones())
				{
					TArray<FMatrix> ComponentSpace;
					ComponentSpace.SetNum(Pose.GetNumBones());
					for (int32 Bone = 0; Bone < Pose.GetNumBones(); ++Bone)
					{
						const FMatrix Local = Pose[Bone].GetLocalMatrix();
						const int32 Parent = Source->GetRefSkeleton()[Bone].ParentIndex;
						ComponentSpace[Bone] = Parent < 0 ? Local : Local * ComponentSpace[Parent];
					}
					FSkeletalMeshObjectCPUSkin Skin(Source);
					Skin.Update(ComponentSpace);
					if (const TArray<FVertex>* Skinned = Skin.GetCPUSkinnedVertices()) Vertices = *Skinned;
				}
			}
		}
		UStaticMesh* Mesh = NewObject<UStaticMesh>();
		Mesh->MeshData.Vertices = Vertices;
		Mesh->MeshData.Indices = LOD.Indices;
		FVector Min(FLT_MAX), Max(-FLT_MAX);
		for (const FVertex& Vertex : Vertices)
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Min[Axis] = std::min(Min[Axis], Vertex.Position[Axis]);
				Max[Axis] = std::max(Max[Axis], Vertex.Position[Axis]);
			}
		Mesh->MeshData.AABB = FBox(Min, Max);
		for (const FSkeletalMeshSection& Section : LOD.Sections)
			Mesh->MeshData.Sections.Add({ Section.StartIndex, Section.IndexCount, Section.MaterialSlotIndex });
		for (int32 Slot = 0; Slot < Source->GetMaterialSlots().Num(); ++Slot)
		{
			const FSkeletalMaterialSlot& SourceSlot = Source->GetMaterialSlots()[Slot];
			FStaticMaterialSlot TargetSlot;
			static_cast<FImportedMaterialProperties&>(TargetSlot) =
				static_cast<const FImportedMaterialProperties&>(SourceSlot);
			TargetSlot.Name = SourceSlot.Name;
			TargetSlot.BaseColor = SourceSlot.BaseColor;
			TargetSlot.DiffuseTexturePath = SourceSlot.DiffuseTexturePath;
			TargetSlot.NormalTexturePath = SourceSlot.NormalTexturePath;
			Mesh->MeshData.MaterialSlots.Add(std::move(TargetSlot));
			Mesh->Materials.Add(Source->GetMaterial(static_cast<uint32>(Slot)));
		}
		Mesh->VertexBuffer = RenderCommand::CreateStaticVertexBuffer(
			Vertices.GetData(), static_cast<uint32>(Vertices.Num() * sizeof(FVertex)), sizeof(FVertex));
		Mesh->IndexBuffer = RenderCommand::CreateStaticIndexBuffer(
			LOD.Indices.GetData(), static_cast<uint32>(LOD.Indices.Num()));
		if (!Mesh->VertexBuffer || !Mesh->IndexBuffer) return nullptr;
		Mesh->RebuildRenderData();
		UAssetManager::Get().RegisterAsset(Key, Mesh);
		return Mesh;
	}

	class FZombieCrowdSceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		explicit FZombieCrowdSceneProxy(UZombieCrowdComponent* InComponent)
			: FPrimitiveSceneProxy(InComponent) { bCastsShadow = false; }
		void UpdateRenderState() override { FPrimitiveSceneProxy::UpdateRenderState(); bCastsShadow = false; }
		bool HasDynamicRelevance() const override { return true; }
		void GetDynamicMeshElements(const FViewContext& View, FMeshElementCollector& Collector, uint32) const override
		{
			if (View.bShadowPass) return;
			const auto* Component = static_cast<const UZombieCrowdComponent*>(GetComponent());
			const auto& Meshes = Component->GetCrowdMeshes();
			const auto& Zombies = Component->GetInstances();
			if (Meshes.IsEmpty() || Zombies.IsEmpty()) return;
			for (auto& Group : Scratch) Group.Reset();
			const FFrustumPlanes Frustum = ExtractFrustumPlanes(View.ViewProjection);
			for (int32 Index = 0; Index < Zombies.Num(); ++Index)
			{
				const auto& Zombie = Zombies[Index];
				if (!IsAABBInFrustum({ Zombie.Position, FVector(1.5f) }, Frustum)) continue;
				const FMatrix M = FTransform(FRotator(0.0f, Zombie.Yaw, 0.0f),
					Zombie.Position + FVector(0.0f, 0.0f, -0.85f), FVector(Zombie.Scale)).GetLocalMatrix();
				const int32 Pose = std::clamp(static_cast<int32>(Zombie.Phase * CrowdPoseCount), 0, CrowdPoseCount - 1);
				auto& Instance = Scratch[Pose].AddDefaulted_GetRef();
				Instance.Transform0 = FVector4(M.M[0][0], M.M[1][0], M.M[2][0], M.M[3][0]);
				Instance.Transform1 = FVector4(M.M[0][1], M.M[1][1], M.M[2][1], M.M[3][1]);
				Instance.Transform2 = FVector4(M.M[0][2], M.M[1][2], M.M[2][2], M.M[3][2]);
				Instance.Color = FLinearColor(1.0f, 1.0f, 1.0f);
			}
			for (int32 Pose = 0; Pose < CrowdPoseCount; ++Pose)
			{
				UStaticMesh* Mesh = Meshes.IsValidIndex(Pose) ? Meshes[Pose] : nullptr;
				if (!Mesh || !Mesh->GetVertexBuffer() || !Mesh->GetIndexBuffer() || Scratch[Pose].IsEmpty()) continue;
				if (!InstanceBuffers[Pose] || Capacities[Pose] < Scratch[Pose].Num())
				{
					Capacities[Pose] = std::max(1250, Scratch[Pose].Num());
					InstanceBuffers[Pose] = RenderCommand::CreateDynamicVertexBuffer(
						static_cast<uint32>(Capacities[Pose] * sizeof(FParticleMeshInstance)), sizeof(FParticleMeshInstance));
				}
				if (!InstanceBuffers[Pose]) continue;
				RenderCommand::UpdateBufferData(InstanceBuffers[Pose].get(), Scratch[Pose].GetData(),
					static_cast<uint32>(Scratch[Pose].Num() * sizeof(FParticleMeshInstance)));
				VertexFactories[Pose].Init(Mesh->GetVertexBuffer(), Mesh->GetIndexBuffer(), InstanceBuffers[Pose].get());
				for (const FStaticMeshSection& Section : Mesh->GetMeshData().Sections)
				{
					UMaterialInterface* Material = Mesh->GetMaterial(Section.MaterialSlotIndex);
					if (!Material || Section.IndexCount == 0) continue;
					FMeshBatch& Batch = Collector.AddMeshDefaulted();
					Batch.VertexFactory = &VertexFactories[Pose];
					Batch.Mesh = Mesh;
					Batch.Material = Material;
					Batch.MeshSortID = Mesh->SortID;
					Batch.bIsParticle = true;
					Batch.bCastShadow = false;
					Batch.bUsesGPUScene = false;
					FMeshBatchElement& Element = Batch.Elements.AddDefaulted_GetRef();
					Element.IndexBuffer = Mesh->GetIndexBuffer();
					Element.WorldMatrix = Collector.StoreWorldMatrix(FMatrix::Identity);
					Element.FirstIndex = Section.StartIndex;
					Element.IndexCount = Section.IndexCount;
					Element.InstanceCount = static_cast<uint32>(Scratch[Pose].Num());
					Element.bReceiveShadow = false;
					Element.bReceiveDecal = false;
				}
			}
		}
	private:
		mutable std::array<TUniquePtr<FVertexBuffer>, CrowdPoseCount> InstanceBuffers;
		mutable std::array<int32, CrowdPoseCount> Capacities{};
		mutable std::array<FMeshParticleVertexFactory, CrowdPoseCount> VertexFactories;
		mutable std::array<TArray<FParticleMeshInstance>, CrowdPoseCount> Scratch;
	};
}

void UZombieCrowdComponent::BeginPlay()
{
	Super::BeginPlay();
	for (int32 Pose = 0; Pose < CrowdPoseCount; ++Pose) CrowdMeshes.Add(BuildCrowdMesh(Pose));
	// 군중 메시 생성 실패 확인용
	int32 ValidMeshCount = 0;
	for (UStaticMesh* Mesh : CrowdMeshes) if (Mesh) ++ValidMeshCount;
	KRS_LOG(Info, "[ZombieCrowd] meshes built {}/{}", ValidMeshCount, CrowdPoseCount);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MarkRenderStateDirty();
}

void UZombieCrowdComponent::SetZombies(const FZombieDataStore& Zombies)
{
	Instances.Reset();
	for (const FZombieData& Zombie : Zombies.GetAll())
	{
		if (!Zombie.bAlive || Zombie.LOD == EZombieLOD::Combat) continue;
		const float Yaw = Zombie.Velocity.SizeSquared() > 0.001f
			? std::atan2(Zombie.Velocity.Y, Zombie.Velocity.X) * (180.0f / PI) : 0.0f;
		const float Scale = 0.81f + static_cast<float>((Zombie.Handle.Index * 17u) % 9u) * 0.01f;
		Instances.Add({ Zombie.Position, Yaw, Zombie.AnimationPhase, Scale });
	}
	UpdateBounds();
}

void UZombieCrowdComponent::SetInstances(const TArray<FZombieCrowdInstance>& InInstances)
{
	Instances = InInstances;
	UpdateBounds();
}

void UZombieCrowdComponent::UpdateBounds()
{
	FVector Min(FLT_MAX), Max(-FLT_MAX);
	for (const FZombieCrowdInstance& Zombie : Instances)
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Min[Axis] = std::min(Min[Axis], Zombie.Position[Axis] - 2.0f);
			Max[Axis] = std::max(Max[Axis], Zombie.Position[Axis] + 2.0f);
		}
	CrowdBounds = Instances.IsEmpty() ? FBox(FVector(-1.0f), FVector(1.0f)) : FBox(Min, Max);
	if (FPrimitiveSceneProxy* Proxy = GetSceneProxy())
		if (FScene* Scene = Proxy->GetScene()) Scene->MarkDirty(Proxy);
}

FPrimitiveSceneProxy* UZombieCrowdComponent::CreateSceneProxy()
{
	return new FZombieCrowdSceneProxy(this);
}

FBox UZombieCrowdComponent::CalcBounds() const
{
	return CrowdBounds;
}
