#include "EnginePCH.h"
#include "Render/GameplayOutlineRenderer.h"
#include "Render/LineBatcher.h"
#include "Render/OutlineData.h"
#include "Render/RenderCommand.h"
#include "Render/RenderResourceManager.h"
#include "Render/SceneView.h"
#include "Render/SkeletalMeshObject.h"
#include "Render/VertexFactory.h"
#include "Render/Mesh.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Game/EscapeHUD.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/World/PickupActor.h"
#include "LevelSequence/LevelSequenceActor.h"
#include "LevelSequence/LevelSequencePlayer.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include <algorithm>

namespace
{
	void DrawPickupBounds(UWorld& World, const FSceneView& View)
	{
		FLineBatcher* Lines = World.LineBatcher.get();
		if (!Lines) return;

		Lines->BeginFrame();
		for (ULevel* Level : World.GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
			{
				const auto* Pickup = Cast<APickupActor>(Actor);
				if (!Pickup || World.IsPendingDestroy(Pickup)) continue;
				if (const UBoxComponent* Box = Pickup->GetInteractBox())
					Box->DrawDebug(Lines, FVector4(0.2f, 1.0f, 0.45f, 1.0f));
			}
		}
		Lines->OnRender(View.ViewProjectionMatrix, EDepthStencilState::ReadOnly);
		Lines->BeginFrame();
	}

	// 시퀀스 재생 또는 인트로 진행 중인지 확인한다
	bool IsSequenceActive(UWorld& World)
	{
		if (UCoopGameInstance* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(&World)))
		{
			if (Instance->IsIntroPending()) return true;
		}
		if (GEngine)
		{
			if (FWorldContext* Context = GEngine->GetWorldContextFromWorld(&World))
			{
				if (Context->GameViewport && Context->GameViewport->GetCameraComponent())
					return true;
			}
		}
		for (ULevel* Level : World.GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
			{
				ALevelSequenceActor* SeqActor = Cast<ALevelSequenceActor>(Actor);
				if (!SeqActor || World.IsPendingDestroy(SeqActor)) continue;
				ULevelSequencePlayer* SeqPlayer = SeqActor->GetSequencePlayer();
				if (SeqPlayer && SeqPlayer->GetPlaybackStatus() != EMovieScenePlayerStatus::Stopped)
					return true;
			}
		}
		return false;
	}
}

FGameplayOutlineRenderer::FGameplayOutlineRenderer()
{
	static_assert(sizeof(FOutlineData) == 224, "Outline constant buffer layout mismatch");
	MaskPipeline.Topology = EPrimitiveTopology::TriangleList;
	MaskPipeline.RasterizerState = ERasterizerState::SolidNone;
	MaskPipeline.BlendState = EBlendState::NoColorWrite;
	MaskPipeline.DepthStencilState = EDepthStencilState::StencilMask;
	OutlinePipeline.Topology = EPrimitiveTopology::TriangleList;
	OutlinePipeline.RasterizerState = ERasterizerState::SolidNone;
	OutlinePipeline.BlendState = EBlendState::Opaque;
	OutlinePipeline.DepthStencilState = EDepthStencilState::StencilOutline;
}

void FGameplayOutlineRenderer::Render(UWorld& World, const FSceneView& View, uint32 Width, uint32 Height)
{
	if (!Width || !Height) return;
	if (IsSequenceActive(World)) return;
	APlayerController* Controller = World.GetPlayerController();
	ASurvivorCharacter* Local = Controller ? Cast<ASurvivorCharacter>(Controller->GetPawn()) : nullptr;
	if (!Local) return;
	if (const auto* HUD = Cast<AEscapeHUD>(Controller->GetHUD()); HUD && HUD->ShowsPickupBounds())
		DrawPickupBounds(World, View);
	if (!Shader) Shader = FRenderResourceManager::GetShaderProgram("EngineResources/Shaders/OutlineShader.hlsl");
	if (!Shader) return;
	if (!ConstantBuffer) ConstantBuffer = RenderCommand::CreateConstantBuffer(sizeof(FOutlineData));
	if (!ConstantBuffer) return;
	MaskPipeline.Shader = Shader;
	OutlinePipeline.Shader = Shader;

	struct FTarget
	{
		const FVertexFactory* VertexFactory;
		FMatrix World;
		FVector4 Color;
	};
	TArray<FTarget> Targets;
	for (ULevel* Level : World.GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			if (!Actor || World.IsPendingDestroy(Actor)) continue;
			if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
			{
				if (Survivor == Local || Survivor->IsSurvivorDead()) continue;
				USkeletalMeshComponent* Mesh = Survivor->GetSkeletalMeshComponent();
				if (!Mesh || !Mesh->IsShown(View.bGameView)) continue;
				if (FSkeletalMeshObject* Object = Mesh->GetMeshObject())
					if (const FVertexFactory* Factory = Object->GetVertexFactory(0); Factory && Factory->IsValid())
						Targets.Add({ Factory, Mesh->GetWorldMatrix(), FVector4(0.18f, 0.75f, 1.0f, 1.0f) });
			}
			else if (auto* Pickup = Cast<APickupActor>(Actor))
			{
				if (!Pickup->ShouldShowOutlineTo(Local)) continue;
				UStaticMeshComponent* Mesh = Pickup->GetPickupMesh();
				if (!Mesh || !Mesh->IsShown(View.bGameView)) continue;
				if (UStaticMesh* StaticMesh = Mesh->GetRenderMesh())
					if (const FVertexFactory* Factory = StaticMesh->GetVertexFactory(); Factory && Factory->IsValid())
					{
						const FVector4 Color = Pickup->Type == EPickupType::Augment
							? FVector4(0.8f, 0.35f, 1.0f, 1.0f)
							: Pickup->Type == EPickupType::Ammo
								? FVector4(0.3f, 1.0f, 0.55f, 1.0f)
								: FVector4(1.0f, 0.8f, 0.2f, 1.0f);
						Targets.Add({ Factory, Mesh->GetWorldMatrix(), Color });
					}
			}
		}
	}
	if (Targets.IsEmpty()) return;
	const float OutlineFar = std::max(View.FarClip, 10000000.0f);
	const FMatrix OutlineProjection = View.bIsPerspective
		? Perspective(FMath::DegreesToRadians(View.FieldOfView), View.AspectRatio, View.NearClip, OutlineFar)
		: Ortho(View.OrthoWidth, View.AspectRatio, View.NearClip, OutlineFar);
	const FMatrix OutlineViewProjection = View.ViewMatrix * OutlineProjection;

	auto Draw = [&](const FPipelineState& BasePipeline, float Thickness)
	{
		for (const FTarget& Target : Targets)
		{
			FPipelineState Pipeline = BasePipeline;
			Pipeline.Shader = FRenderResourceManager::ResolveShader(Shader, Target.VertexFactory->GetType());
			if (!Pipeline.Shader) continue;
			const FMatrix Normal = Target.World.Inverse().GetTransposed();
			const FOutlineData Data{ Target.World, Normal, OutlineViewProjection,
				FVector4(static_cast<float>(Width), static_cast<float>(Height), Thickness, 0.0f), Target.Color };
			RenderCommand::BindPipelineState(Pipeline);
			Target.VertexFactory->Bind();
			RenderCommand::BindConstantBuffer(0, ConstantBuffer.get(), EShaderBindFlagBits::Vertex);
			RenderCommand::UpdateBufferData(ConstantBuffer.get(), &Data, sizeof(Data));
			RenderCommand::DrawIndexed(Target.VertexFactory->GetIndexBuffer()->GetIndexCount());
		}
	};
	Draw(MaskPipeline, 0.0f);
	Draw(OutlinePipeline, 3.0f);
	RenderCommand::SetBlendState(EBlendState::Opaque);
	RenderCommand::SetDepthStencilState(EDepthStencilState::Default);
}
