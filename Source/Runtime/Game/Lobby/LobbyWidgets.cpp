#include "EnginePCH.h"
#include "Game/Lobby/LobbyWidgets.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Game/Lobby/LobbyPawn.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Asset/AssetManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/Actor/SkeletalMeshActor.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Render/SkeletalMesh.h"
#include "Text/Font.h"
#include "UI/Button.h"
#include "UI/EditableTextBox.h"
#include "UI/TextBlock.h"

#include <cmath>
#include <span>

namespace
{
	constexpr const char* CharacterNames[] = { "Nick", "Coach", "Rochelle", "Ellis" };
	constexpr const char* MenuFontPath = "PowerUpSystem/Fonts/DoHyeon.json";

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

void UMainMenuCredits::OnLoaded()
{
	Font = UAssetManager::GetAssetByPath<UFont>(MenuFontPath);
}

void UMainMenuCredits::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	if (!IsVisible()) return;
	const float Opacity = ParentOpacity * RenderOpacity;
	const float Width = 88.0f * CachedScale;
	const float LogoScale = Width / CompassArtWidth;
	const FVector2 LogoOrigin(CachedRect.X + (CachedRect.W - Width) * 0.5f, CachedRect.Y);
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
	FUIRect LineRect{ CachedRect.X, CachedRect.Y + CompassArtHeight * LogoScale + 10.0f * CachedScale, CachedRect.W, LineHeight };
	const FLinearColor TextColor(1.0f, 1.0f, 1.0f, Opacity);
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
	ALobbyPawn* Players[4]{};
	if (UWorld* World = GetOwningWorld())
		if (ULevel* Level = World->GetPersistentLevel())
			for (AActor* Actor : Level->GetActors())
				if (auto* Pawn = Cast<ALobbyPawn>(Actor))
				{
					const uint32 Id = Pawn->GetNetOwnerPlayerId();
					if (Id < 4) Players[Id] = Pawn;
				}
	for (int32 Index = 0; Index < 4; ++Index)
		if (auto* Text = GetWidget<UTextBlock>("Roster" + std::to_string(Index)))
			Text->SetText(Players[Index]
				? Players[Index]->GetPlayerName() + "  [" + CharacterNames[Players[Index]->GetCharacterIndex()] + "]" +
					(Players[Index]->IsReady() ? "  [준비]" : "  [대기]")
				: "빈 자리");
}
