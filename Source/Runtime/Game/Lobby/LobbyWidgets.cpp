#include "EnginePCH.h"
#include "Game/Lobby/LobbyWidgets.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Game/CommonZombieAppearance.h"
#include "Game/ItemTable.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Asset/AssetManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Render/Material.h"
#include "Render/SkeletalMesh.h"
#include "Render/Texture2D.h"
#include "Text/Font.h"
#include "UI/Button.h"
#include "UI/EditableTextBox.h"
#include "UI/TextBlock.h"

#include <cmath>
#include <span>

namespace
{
	constexpr const char* CharacterNames[] = { "Nick", "Coach", "Rochelle", "Ellis" };
	constexpr const char* PreviewMeshBases[] = {
		"FBX/Survivor_Nick/Survivor_Nick", "FBX/Coach_Pistol/Coach_Pistol",
		"FBX/Rochelle_Pistol/Rochelle_Pistol", "FBX/Ellis_Pistol/Ellis_Pistol",
	};
	constexpr const char* PreviewIdleSuffixes[] = {
		"_Pistol_Idle", "_Idle_Standing_pistol", "_Idle_Standing_Pistol", "_Idle_Standing_pistol",
	};
	constexpr const char* WeaponSocket = "ValveBiped.weapon_bone";
	constexpr float PortraitHeight = 0.36f;

	struct FAlleyPatrol
	{
		FVector Center;
		float RadiusX;
		float RadiusY;
		float Period;
		float StartPhase;
		float Scale;
	};
	constexpr float InfectedWalkSpeed = 1.5f;

	// Keep the walkers on their lanes along the L4DCity street.
	const FAlleyPatrol AlleyPatrols[] = {
		{ FVector(48.20f, 66.05f, 0.015f), 2.45f, 0.45f, 16.0f, 0.46f, 0.87f },
		{ FVector(54.00f, 63.05f, 0.015f), 2.10f, 0.65f, 19.0f, 0.14f, 0.81f },
		{ FVector(60.20f, 65.95f, 0.015f), 2.55f, 0.45f, 21.0f, 0.53f, 0.93f },
	};

	// Contours measured in source pixels, relative to the logo's top-left corner.
	constexpr float CompassArtWidth = 707.0f;
	constexpr float CompassArtHeight = 674.0f;
	const FVector2 CompassBorder[] = {
		{ 244, 0 }, { 463, 0 }, { 639, 129 }, { 707, 337 }, { 639, 545 },
		{ 463, 674 }, { 244, 674 }, { 67, 545 }, { 0, 337 }, { 67, 129 },
	};
	const FVector2 CompassFace[] = {
		{ 260, 50 }, { 447, 50 }, { 597, 159 }, { 655, 337 }, { 597, 515 },
		{ 447, 624 }, { 260, 624 }, { 110, 515 }, { 52, 337 }, { 110, 159 },
	};
	const FVector2 CompassNeedle[] = { { 487, 153 }, { 427, 390 }, { 220, 521 }, { 280, 283 } };
	const FVector2 CompassNeedleInset[] = { { 312, 307 }, { 395, 367 }, { 278, 442 } };

	struct FMenuMesh
	{
		FMenuMesh(FVector2 InOrigin, float InScale, float InOpacity)
			: Origin(InOrigin), Scale(InScale), Opacity(InOpacity) {}

		void FillConvex(std::span<const FVector2> Outline, const FLinearColor& Color)
		{
			const uint32 Base = static_cast<uint32>(Vertices.Num());
			FLinearColor Tint = Color;
			Tint.A *= Opacity;
			for (FVector2 Point : Outline)
				Vertices.Add({ Origin + Point * Scale, {}, Tint, 0.0f });
			for (uint32 Index = 1; Index + 1 < Outline.size(); ++Index)
			{
				Indices.Add(Base);
				Indices.Add(Base + Index);
				Indices.Add(Base + Index + 1);
			}
		}

		FVector2 Origin;
		float Scale;
		float Opacity;
		TArray<FUIVertex> Vertices;
		TArray<uint32> Indices;
	};

	UCoopGameInstance* Session(UWorld* World)
	{
		return Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(World));
	}
}

ALobbyCharacterPreview::ALobbyCharacterPreview()
{
	SetFlags(EObjectFlags::RF_Transient);
	SetActorEnableCollision(false);

	USkeletalMeshComponent* Body = GetSkeletalMeshComponent();
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCastShadow(false);
	Body->SetReceiveShadow(false);
	Body->SetPreferGPUSkinning(true);

	Pistol = CreateDefaultSubobject<UStaticMeshComponent>("LobbyPistol");
	Pistol->SetupAttachmentToSocket(Body, WeaponSocket, EAttachmentRule::KeepRelative);
	Pistol->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pistol->SetCastShadow(false);
	Pistol->SetReceiveShadow(false);

	KeyLight = CreateDefaultSubobject<UPointLightComponent>("PortraitKey");
	KeyLight->SetupAttachment(GetRootComponent());
	KeyLight->SetAttenuationRadius(0.43f);
	KeyLight->SetLightColor(FColor(255, 235, 216, 255));
	KeyLight->SetCastShadows(false);

	FillLight = CreateDefaultSubobject<UPointLightComponent>("PortraitFill");
	FillLight->SetupAttachment(GetRootComponent());
	FillLight->SetAttenuationRadius(0.44f);
	FillLight->SetLightColor(FColor(192, 216, 255, 255));
	FillLight->SetCastShadows(false);
	Hide();
}

ALobbyCharacterPreview::~ALobbyCharacterPreview() = default;

bool ALobbyCharacterPreview::SetCharacter(int32 Index)
{
	if (Index < 0 || Index >= static_cast<int32>(std::size(PreviewMeshBases))) return false;
	USkeletalMeshComponent* Body = GetSkeletalMeshComponent();
	if (CharacterIndex == Index) return Body->GetSkeletalMesh() != nullptr;
	CharacterIndex = Index;
	const FString MeshBase(PreviewMeshBases[Index]);
	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(MeshBase + ".fbx.bin");
	UAnimSequence* Idle = UAssetManager::LoadAnimSequence(MeshBase + PreviewIdleSuffixes[Index] + ".anim.bin");
	if (!Mesh || Mesh->GetRenderData().LODRenderData.IsEmpty() || !Idle)
	{
		KRS_LOG(Warning, "Lobby preview: failed to load the pistol pose for {}", CharacterNames[Index]);
		Body->SetSkeletalMesh(nullptr);
		PortraitMaterials.Reset();
		Hide();
		return false;
	}
	BodyBounds = Mesh->GetRenderData().LODRenderData[0].BindAABB;
	Body->SetSkeletalMesh(Mesh);
	PortraitMaterials.Reset();
	for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
	{
		const UMaterial* Original = Cast<UMaterial>(Mesh->GetMaterial(Slot));
		TUniquePtr<UMaterial> PreviewMaterial(UMaterial::CreateInstance(Original));
		if (!PreviewMaterial) continue;
		PreviewMaterial->SpecularColor = FVector(0.15f, 0.15f, 0.15f);
		PreviewMaterial->SpecularFactor = 0.15f;
		PreviewMaterial->Shininess = 12.0f;
		Body->SetMaterial(Slot, PreviewMaterial.get());
		PortraitMaterials.Add(std::move(PreviewMaterial));
	}
	Body->PlayAnimation(Idle, true);
	Body->RefreshAnimationPose();
	Pistol->SetStaticMesh(Body->DoesSocketExist(WeaponSocket)
		? UAssetManager::GetAssetByPath<UStaticMesh>(GetItemDef(EItemId::Pistol).MeshPath) : nullptr);
	return true;
}

void ALobbyCharacterPreview::ShowAt(const FMinimalViewInfo& Camera, FVector2 ScreenCenter, float DeltaTime)
{
	constexpr float Depth = 0.95f;
	const float HalfHeight = Depth * std::tan(FMath::DegreesToRadians(Camera.FOV * 0.5f));
	const FQuat CameraRotation = Camera.Rotation.Quaternion();
	const FVector Forward = CameraRotation.GetForwardVector();
	const FVector Right = CameraRotation.GetRightVector();
	const FVector Up = CameraRotation.GetUpVector();
	const FVector Center = Camera.Location + Forward * Depth
		+ Right * ((ScreenCenter.X * 2.0f - 1.0f) * HalfHeight * Camera.AspectRatio)
		+ Up * ((1.0f - ScreenCenter.Y * 2.0f) * HalfHeight);

	FRotator Facing;
	FVector ToCamera = Camera.Location - Center;
	ToCamera.Z = 0.0f;
	Facing.LookDirection(ToCamera);
	Facing.Yaw += ScreenCenter.X < 0.5f ? 22.0f : -22.0f;

	USkeletalMeshComponent* Body = GetSkeletalMeshComponent();
	const float MeshHeight = FMath::Max(BodyBounds.Max.Z - BodyBounds.Min.Z, 0.01f);
	const float Scale = HalfHeight * 2.0f * PortraitHeight / MeshHeight;
	const FVector MeshCenter = (BodyBounds.Min + BodyBounds.Max) * 0.5f;
	const FVector Feet = Center - Facing.Quaternion().RotateVector(MeshCenter * Scale);
	GetRootComponent()->SetWorldLocationAndRotation(Feet, Facing, false);
	if (Body->GetRelativeScale3D() != FVector(Scale, Scale, Scale))
		Body->SetRelativeScale3D(FVector(Scale, Scale, Scale));
	Body->SetVisibility(true);
	Pistol->SetVisibility(Pistol->GetStaticMesh() != nullptr);

	KeyLight->SetWorldLocation(Center - Forward * 0.20f - Right * 0.07f + Up * 0.13f, false);
	KeyLight->SetIntensity(1.62f);
	FillLight->SetWorldLocation(Center - Forward * 0.20f + Right * 0.13f + Up * 0.03f, false);
	FillLight->SetIntensity(0.86f);

	if (GetWorld()->IsNetClient()) Body->TickComponent(DeltaTime);
}

void ALobbyCharacterPreview::Hide()
{
	GetSkeletalMeshComponent()->SetVisibility(false);
	Pistol->SetVisibility(false);
	KeyLight->SetIntensity(0.0f);
	FillLight->SetIntensity(0.0f);
}

void UMainMenuCredits::OnLoaded()
{
	Font = UAssetManager::GetDefaultFont();
	AwardIcon = AwardIconPath.empty() ? nullptr : UAssetManager::Get().LoadTexture(AwardIconPath);
}

void UMainMenuCredits::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	if (!IsVisible()) return;
	const float Opacity = ParentOpacity * RenderOpacity;
	const float CompassTop = CachedRect.Y + CachedRect.H - 168.0f * CachedScale;
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, Opacity);
	const FUIRect CaptionRect{ CachedRect.X, CompassTop - 60.0f * CachedScale, CachedRect.W, 24.0f * CachedScale };
	if (AwardIcon && AwardIcon->GetWidth() > 0)
	{
		const float IconWidth = CachedRect.W - 16.0f * CachedScale;
		const float IconHeight = IconWidth * static_cast<float>(AwardIcon->GetHeight()) / AwardIcon->GetWidth();
		const FUIRect IconRect{
			CachedRect.X + (CachedRect.W - IconWidth) * 0.5f,
			CaptionRect.Y - 6.0f * CachedScale - IconHeight, IconWidth, IconHeight
		};

		constexpr float Diagonal = 0.70710678f;
		const FVector2 OutlineDirections[] = {
			{ -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 },
			{ -Diagonal, -Diagonal }, { Diagonal, -Diagonal }, { -Diagonal, Diagonal }, { Diagonal, Diagonal },
		};
		const float OutlineWidth = FMath::Max(1.0f, 2.0f * CachedScale);
		const FLinearColor OutlineColor(0.0f, 0.0f, 0.0f, Opacity);
		for (const FVector2& Direction : OutlineDirections)
		{
			FUIRect OutlineRect = IconRect;
			OutlineRect.X += Direction.X * OutlineWidth;
			OutlineRect.Y += Direction.Y * OutlineWidth;
			DrawList.AddImageMask(OutlineRect, AwardIcon, OutlineColor);
		}
		DrawList.AddImageMask(IconRect, AwardIcon, TextColor);
		if (Font)
			DrawList.AddText(CaptionRect, AwardCaption, *Font, 21.0f * CachedScale, TextColor, 1);
	}

	const float Width = 88.0f * CachedScale;
	const float LogoScale = Width / CompassArtWidth;
	const FVector2 LogoOrigin(CachedRect.X + (CachedRect.W - Width) * 0.5f, CompassTop);
	const FLinearColor Green(68.0f / 255.0f, 181.0f / 255.0f, 121.0f / 255.0f, 1.0f);
	const FLinearColor White(1.0f, 1.0f, 1.0f, 1.0f);
	FMenuMesh Logo(LogoOrigin, LogoScale, Opacity);
	Logo.FillConvex(CompassBorder, Green);
	Logo.FillConvex(CompassFace, White);
	Logo.FillConvex(CompassNeedle, Green);
	Logo.FillConvex(CompassNeedleInset, White);
	DrawList.AddMesh(Logo.Vertices, Logo.Indices);

	if (!Font) return;
	const float LineHeight = 24.0f * CachedScale;
	FUIRect LineRect{ CachedRect.X, CompassTop + CompassArtHeight * LogoScale + 10.0f * CachedScale, CachedRect.W, LineHeight };
	for (const FString& Line : Lines)
	{
		DrawList.AddText(LineRect, Line, *Font, 21.0f * CachedScale, TextColor, 1);
		LineRect.Y += LineHeight;
	}
}

void UMenuStreetWidget::NativeConstruct()
{
	UWorld* World = GetOwningWorld();
	if (!World || !World->GetPersistentLevel()) return;

	const bool bClient = World->IsNetClient();
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		if (!StreetCamera) StreetCamera = Cast<ACameraActor>(Actor);
		if (bClient)
			if (auto* Light = Cast<AMenuFlickeringSpotLight>(Actor))
				ClientStreetLights.Add(Light);
	}
	if (!StreetCamera) return;
	StreetCamera->GetCameraComponent()->SetFieldOfView(52.0f);
	StreetCamera->GetCameraComponent()->SetFarZ(160.0f);
	for (AMenuFlickeringSpotLight* Light : ClientStreetLights)
		Light->BeginPlay();

	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>("FBX/Infected_Common/Infected_Common.fbx.bin");
	UAnimSequence* Walk = UAssetManager::LoadAnimSequence("FBX/Infected_Common/Infected_Common_Skeleton_Walk.anim.bin");
	if (!Mesh || !Walk)
	{
		KRS_LOG(Warning, "Menu street: unable to load the common infected walk assets");
		return;
	}

	for (const FAlleyPatrol& Patrol : AlleyPatrols)
	{
		UClass* ZombieClass = ASkeletalMeshActor::StaticClass();
		auto* Zombie = Cast<ASkeletalMeshActor>(bClient ? World->SpawnClientPresentationActor(ZombieClass)
			: World->SpawnActor(ZombieClass));
		AlleyZombies.Add(Zombie);
		if (!Zombie) continue;
		USkeletalMeshComponent* Model = Zombie->GetSkeletalMeshComponent();
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Model->SetPreferGPUSkinning(true);
		Model->SetRelativeScale3D(FVector(Patrol.Scale, Patrol.Scale, Patrol.Scale));
		Model->SetSkeletalMesh(Mesh);
		const int32 Appearance = CommonZombieAppearance::PickRandom(true);
		CommonZombieAppearance::ApplyCompassShirt(*Model, Appearance == CommonZombieAppearance::CompassAppearance);
		Model->PlayAnimation(Walk, true);
	}
}

void UMenuStreetWidget::NativeTick(float DeltaTime)
{
	UWorld* World = GetOwningWorld();
	if (!World || !StreetCamera) return;

	APlayerController* Controller = World->GetPlayerController();
	APlayerCameraManager* Camera = Controller ? Controller->GetCameraManager() : nullptr;
	// Replication can bind a lobby pawn after the camera has already been set.
	if (Camera && Camera->GetViewTarget().Target != StreetCamera)
	{
		Camera->SetViewTarget(StreetCamera);
		Camera->UpdateCamera(0.0f);
	}

	UCoopGameInstance* Instance = Session(World);
	const float StreetTime = Instance ? Instance->GetMenuStreetTime() : World->GetTimeSeconds();
	const bool bClient = World->IsNetClient();
	for (int32 Index = 0; Index < AlleyZombies.Num(); ++Index)
	{
		ASkeletalMeshActor* Zombie = AlleyZombies[Index];
		if (!Zombie) continue;
		const FAlleyPatrol& Patrol = AlleyPatrols[Index];
		const float AngularSpeed = 2.0f * PI / Patrol.Period;
		const float Phase = 2.0f * PI * Patrol.StartPhase + StreetTime * AngularSpeed;
		const float Cos = std::cos(Phase);
		const float Sin = std::sin(Phase);
		const FVector Location = Patrol.Center + FVector(Patrol.RadiusX * Cos, Patrol.RadiusY * Sin, 0.0f);
		const FVector Velocity = FVector(-Patrol.RadiusX * Sin, Patrol.RadiusY * Cos, 0.0f) * AngularSpeed;
		FRotator Facing;
		Facing.LookDirection(Velocity);
		Zombie->GetRootComponent()->SetWorldLocationAndRotation(Location, Facing, false);
		USkeletalMeshComponent* Model = Zombie->GetSkeletalMeshComponent();
		if (UAnimSingleNodeInstance* Animation = Model->GetSingleNodeInstance())
		{
			const float PlayRate = Velocity.Size() / (InfectedWalkSpeed * Patrol.Scale);
			const float Length = Animation->GetLength();
			if (!bAlleyWalkStarted && Length > 0.0f)
				Animation->SetPosition(std::fmod(Patrol.StartPhase * Length + StreetTime * PlayRate, Length));
			Animation->SetPlayRate(PlayRate);
		}
		if (bClient) Model->TickComponent(DeltaTime);
	}
	bAlleyWalkStarted = true;
	for (AMenuFlickeringSpotLight* Light : ClientStreetLights)
		Light->TickClientPresentation(DeltaTime);
}

void UMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	auto* PortBox = GetWidget<UEditableTextBox>("PortBox");
	auto* ConnectButton = GetWidget<UButton>("ConnectButton");
	if (PortBox) { PortBox->SetText("7777"); PortBox->Visibility = static_cast<int32>(EUIVisibility::Hidden); }
	if (ConnectButton) ConnectButton->Visibility = static_cast<int32>(EUIVisibility::Hidden);
	if (auto* Button = GetWidget<UButton>("FindButton"))
		Button->OnClicked = [PortBox, ConnectButton]
		{
			if (PortBox) PortBox->Visibility = static_cast<int32>(EUIVisibility::Visible);
			if (ConnectButton) ConnectButton->Visibility = static_cast<int32>(EUIVisibility::Visible);
		};
	if (auto* Button = GetWidget<UButton>("CreateButton"))
		Button->OnClicked = [this] { if (auto* Instance = Session(GetOwningWorld())) Instance->CreateLobby(); };
	auto Connect = [this, PortBox]
	{
		if (!PortBox) return;
		const FString& Text = PortBox->GetText();
		if (Text.empty()) return;
		const size_t Colon = Text.find(':');
		const bool bAddressOnly = Colon == FString::npos && Text.find('.') != FString::npos;
		const FString PortText = bAddressOnly ? "7777" : Colon == FString::npos ? Text : Text.substr(Colon + 1);
		const FString Address = bAddressOnly ? Text : Colon == FString::npos ? FString() : Text.substr(0, Colon);
		if (PortText.empty() || PortText.size() > 5 || (Colon != FString::npos && Address.empty())) return;
		int32 Port = 0;
		for (char Digit : PortText)
		{
			if (Digit < '0' || Digit > '9') return;
			Port = Port * 10 + Digit - '0';
		}
		if (Port > 0 && Port < 65535)
			if (auto* Instance = Session(GetOwningWorld()))
			{
				if (Address.empty()) Instance->FindLobby(static_cast<uint16>(Port));
				else Instance->JoinByAddress(Address, static_cast<uint16>(Port));
			}
	};
	if (ConnectButton) ConnectButton->OnClicked = Connect;
	if (PortBox) PortBox->OnCommitted = [Connect](const FString&) { Connect(); };
}

void UMainMenuWidget::NativeTick(float DeltaTime)
{
	Super::NativeTick(DeltaTime);
	if (auto* Text = GetWidget<UTextBlock>("StatusText"))
		if (auto* Instance = Session(GetOwningWorld())) Text->SetText(Instance->GetSessionStatus());
}

ALobbyPawn* ULobbyWidget::FindLocalPawn() const
{
	UWorld* World = GetOwningWorld();
	if (!World) return nullptr;
	const APlayerController* Controller = World->GetPlayerController();
	const uint32 PlayerId = Controller ? Controller->GetNetPlayerId() : LanInvalidPlayerId;
	if (PlayerId == LanInvalidPlayerId) return nullptr;
	if (ULevel* Level = World->GetPersistentLevel())
		for (AActor* Actor : Level->GetActors())
			if (auto* Pawn = Cast<ALobbyPawn>(Actor))
				if (Pawn->GetNetOwnerPlayerId() == PlayerId) return Pawn;
	return nullptr;
}

void ULobbyWidget::NativeConstruct()
{
	Super::NativeConstruct();
	for (int32 Index = 0; Index < 4; ++Index)
		if (auto* Button = GetWidget<UButton>("CharacterButton" + std::to_string(Index)))
			Button->OnClicked = [this, Index]
			{
				if (auto* Pawn = FindLocalPawn()) Pawn->ServerSelectCharacter(Index);
			};
	auto SetName = [this]
	{
		auto* Pawn = FindLocalPawn();
		auto* NameBox = GetWidget<UEditableTextBox>("NameBox");
		if (Pawn && NameBox) Pawn->ServerSetName(NameBox->GetText());
	};
	if (auto* Button = GetWidget<UButton>("SetNameButton")) Button->OnClicked = SetName;
	if (auto* NameBox = GetWidget<UEditableTextBox>("NameBox"))
		NameBox->OnCommitted = [SetName](const FString&) { SetName(); };
	if (auto* Button = GetWidget<UButton>("ReadyButton"))
		Button->OnClicked = [this]
		{
			if (auto* Pawn = FindLocalPawn()) Pawn->ServerSetReady(!Pawn->IsReady());
		};
	if (auto* Button = GetWidget<UButton>("StartButton"))
		Button->OnClicked = [this]
		{
			if (UWorld* World = GetOwningWorld())
				if (auto* Mode = Cast<ALobbyGameMode>(World->GetGameMode())) Mode->RequestStartGame();
		};
	if (auto* Button = GetWidget<UButton>("LeaveButton"))
		Button->OnClicked = [this] { if (auto* Instance = Session(GetOwningWorld())) Instance->LeaveLobby(); };
}

void ULobbyWidget::NativeDestruct()
{
	if (UWorld* World = GetOwningWorld())
	{
		for (ALobbyCharacterPreview*& Preview : CharacterPreviews)
		{
			if (!Preview) continue;
			if (World->IsNetClient()) World->DestroyUnboundClientMapActor(Preview);
			else World->DestroyActor(Preview);
			Preview = nullptr;
		}
	}
	Super::NativeDestruct();
}

void ULobbyWidget::NativeTick(float DeltaTime)
{
	Super::NativeTick(DeltaTime);
	if (auto* Instance = Session(GetOwningWorld()))
	{
		if (auto* Text = GetWidget<UTextBlock>("PortText"))
			Text->SetText("방 포트: " + std::to_string(Instance->GetSessionPort()));
		if (auto* Text = GetWidget<UTextBlock>("StatusText")) Text->SetText(Instance->GetSessionStatus());
	}
	ALobbyPawn* LocalPawn = FindLocalPawn();
	if (auto* Button = GetWidget<UButton>("StartButton"))
	{
		UWorld* World = GetOwningWorld();
		auto* Mode = World ? Cast<ALobbyGameMode>(World->GetGameMode()) : nullptr;
		const bool bHost = Mode && LocalPawn && LocalPawn->GetNetOwnerPlayerId() == AGameSession::HostSlotIndex;
		const bool bCanStart = bHost && Mode->AreAllPlayersReady();
		Button->Visibility = static_cast<int32>(bHost ? (bCanStart ? EUIVisibility::Visible : EUIVisibility::HitTestInvisible) : EUIVisibility::Collapsed);
		Button->RenderOpacity = bCanStart ? 1.0f : 0.45f;
	}
	if (LocalPawn)
		if (auto* Instance = Session(GetOwningWorld()))
			Instance->SaveCharacterSelection(LocalPawn->GetNetOwnerPlayerId(), LocalPawn->GetCharacterIndex());
	for (int32 Index = 0; Index < 4; ++Index)
		if (auto* Label = GetWidget<UTextBlock>("CharacterButtonLabel" + std::to_string(Index)))
			Label->SetText(FString(LocalPawn && LocalPawn->GetCharacterIndex() == Index ? "> " : "") + CharacterNames[Index]);
	if (!bNameInitialized && LocalPawn && !LocalPawn->GetPlayerName().empty())
	{
		if (auto* Box = GetWidget<UEditableTextBox>("NameBox")) Box->SetText(LocalPawn->GetPlayerName());
		bNameInitialized = true;
	}
	if (auto* Label = GetWidget<UTextBlock>("ReadyButtonLabel"))
		Label->SetText(LocalPawn && LocalPawn->IsReady() ? "준비 취소" : "준비");

	UpdatePlayerPreviews(DeltaTime);
}

void ULobbyWidget::UpdatePlayerPreviews(float DeltaTime)
{
	UWorld* World = GetOwningWorld();
	if (!World || !World->GetPersistentLevel()) return;

	ALobbyPawn* Players[4]{};
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		if (auto* Pawn = Cast<ALobbyPawn>(Actor))
		{
			const uint32 Id = Pawn->GetNetOwnerPlayerId();
			if (Id < std::size(Players)) Players[Id] = Pawn;
		}
	}

	const APlayerController* Controller = World->GetPlayerController();
	const APlayerCameraManager* Camera = Controller ? Controller->GetCameraManager() : nullptr;
	const bool bCanShowModel = Camera && Camera->HasCameraCache();
	FMinimalViewInfo View;
	if (bCanShowModel)
	{
		View = Camera->GetCameraCachePOV();
		if (CachedRect.H > 0.0f) View.AspectRatio = CachedRect.W / CachedRect.H;
	}

	for (int32 Index = 0; Index < 4; ++Index)
	{
		auto* Caption = GetWidget<UTextBlock>("Roster" + std::to_string(Index));
		ALobbyCharacterPreview*& Preview = CharacterPreviews[Index];
		const ALobbyPawn* Pawn = Players[Index];
		const int32 Selected = Pawn ? Pawn->GetCharacterIndex() : INDEX_NONE;
		const bool bHasCharacter = Selected >= 0 && Selected < static_cast<int32>(std::size(CharacterNames));
		if (!Caption)
		{
			if (Preview) Preview->Hide();
			continue;
		}

		Caption->SetText(bHasCharacter
			? (Pawn->GetPlayerName().empty() ? FString("접속 중") : Pawn->GetPlayerName())
				+ "  [" + CharacterNames[Selected] + "]" + (Pawn->IsReady() ? "  [준비]" : "  [대기]")
			: "빈 자리");
		Caption->ColorAndOpacity.A = bHasCharacter ? 1.0f : 0.65f;
		Caption->FontSize = 26.0f;
		const float CaptionWidth = Caption->GetDesiredSize().X * Caption->GetCachedScale();
		if (Caption->GetCachedRect().W > 0.0f && CaptionWidth > Caption->GetCachedRect().W)
			Caption->FontSize *= Caption->GetCachedRect().W / CaptionWidth;

		if (!bHasCharacter || !bCanShowModel)
		{
			if (Preview) Preview->Hide();
			continue;
		}
		if (!Preview)
		{
			UClass* PreviewClass = ALobbyCharacterPreview::StaticClass();
			Preview = Cast<ALobbyCharacterPreview>(World->IsNetClient()
				? World->SpawnClientPresentationActor(PreviewClass) : World->SpawnActor(PreviewClass));
		}
		if (Preview && Preview->SetCharacter(Selected))
		{
			const FVector2 ModelCenter(
				(Caption->Anchors.X + Caption->Anchors.Z) * 0.5f,
				Caption->Anchors.Y - PortraitHeight * 0.5f - 0.03f);
			Preview->ShowAt(View, ModelCenter, DeltaTime);
		}
	}
}
