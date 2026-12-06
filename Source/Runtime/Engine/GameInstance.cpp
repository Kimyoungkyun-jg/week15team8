#include "EnginePCH.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Network/LanNetDriver.h"
#include "UObject/UObjectHash.h"

#include "Serialization/JsonArchive.h"

UGameInstance::UGameInstance() = default;

UGameInstance* UGameInstance::CreateConfigured(const FString& ClassName)
{
	UClass* Class = ClassName.empty() ? StaticClass() : FindClass(ClassName);
	if (!Class || !Class->IsChildOf(StaticClass()) || !Class->Constructor)
	{
		KRS_LOG(Warning, "Invalid GameInstance class '{}'; using UGameInstance", ClassName);
		Class = StaticClass();
	}
	return NewObject<UGameInstance>(nullptr, Class);
}

UGameInstance::~UGameInstance()
{
	ShutdownNetDriver();
}

void UGameInstance::Shutdown()
{
	ShutdownNetDriver();
	if (!WorldContext) return;
	if (WorldContext->GameViewport)
	{
		WorldContext->GameViewport->Reset();
		WorldContext->GameViewport.reset();
	}
	WorldContext->OwningGameInstance = nullptr;
	WorldContext = nullptr;
}

UWorld* UGameInstance::GetWorld() const
{
	return WorldContext ? WorldContext->World() : nullptr;
}

void UGameInstance::SetWorldContext(FWorldContext* Context)
{
	WorldContext = Context;
	if (Context) Context->OwningGameInstance = this;
}

bool UGameInstance::InitializeForPlayInEditor(int32 PIEInstance)
{
	UEngine* Engine = GetEngine();
	if (!Engine) return false;
	FWorldContext* Context = Engine->GetWorldContextFromPIEInstance(PIEInstance);
	if (!Context || !Engine->GetEditorWorld()) return false;
	SetWorldContext(Context);
	if (!Engine->CreatePIEWorldByDuplication(*Context, Engine->GetEditorWorld())) return false;
	Init();
	return true;
}

bool UGameInstance::StartPlayInEditorGameInstance()
{
	return StartGameInstance();
}

bool UGameInstance::InitializeStandalone(const FString& MapPath)
{
	if (!WorldContext) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, true);
	if (!World) return false;
	// 로드에 실패해도 컨텍스트가 월드를 가지고 있어야 DestroyWorldContext가 지운다.
	WorldContext->SetCurrentWorld(World);
	if (!LoadWorldScene(World, MapPath))
	{
		KRS_LOG(Error, "Failed to load startup map: {}", MapPath);
		return false;
	}
	SetMapIdentifier(MapPath);
	Init();
	return true;
}

bool UGameInstance::LoadWorldScene(UWorld* World, const FString& MapPath)
{
	return FJsonArchive::LoadWorld(World, MapPath);
}

bool UGameInstance::StartGameInstance()
{
	UWorld* World = GetWorld();
	if (!World || !WorldContext) return false;
	World->SetNetMode(PendingNetMode);
	WorldContext->GameViewport = MakeShared<FGameViewportClient>();
	WorldContext->GameViewport->Init(*WorldContext, GetEngine());
	World->BeginPlay();
	return true;
}

void UGameInstance::PrepareWorldTravel()
{
	if (NetDriver) NetDriver->PrepareWorldTravel();
}

void UGameInstance::AttachTraveledWorld(UWorld* NewWorld, const FString& MapPath)
{
	if (!NewWorld) return;
	NewWorld->SetNetMode(PendingNetMode);
	SetMapIdentifier(MapPath);
	if (NetDriver) NetDriver->SetWorld(NewWorld);
}

bool UGameInstance::StartListenServer(uint16 Port)
{
	ShutdownNetDriver();

	PendingNetMode = EWorldNetMode::ListenServer;
	if (UWorld* World = GetWorld())
	{
		World->SetNetMode(EWorldNetMode::ListenServer);
	}

	TUniquePtr<FLanNetDriver> Driver = MakeUnique<FLanNetDriver>();
	Driver->SetWorld(GetWorld());
	Driver->SetMapIdentifier(MapIdentifier);
	if (!Driver->InitListen(Port))
	{
		return false;
	}

	NetDriver = std::move(Driver);
	return true;
}

bool UGameInstance::ConnectToListenServer(const FString& HostAddress, uint16 Port)
{
	ShutdownNetDriver();

	PendingNetMode = EWorldNetMode::Client;
	if (UWorld* World = GetWorld())
	{
		World->SetNetMode(EWorldNetMode::Client);
	}

	TUniquePtr<FLanNetDriver> Driver = MakeUnique<FLanNetDriver>();
	Driver->SetWorld(GetWorld());
	Driver->SetMapIdentifier(MapIdentifier);
	if (!Driver->InitClient(HostAddress, Port))
	{
		return false;
	}

	NetDriver = std::move(Driver);
	return true;
}

void UGameInstance::ShutdownNetDriver()
{
	if (NetDriver)
	{
		NetDriver->Shutdown();
		NetDriver.reset();
	}
}

void UGameInstance::TickNetDispatch()
{
	if (!NetDriver)
	{
		return;
	}
	NetDriver->SetWorld(GetWorld());
	NetDriver->TickDispatch();
}

void UGameInstance::CaptureReplicationState(float DeltaTime)
{
	if (!NetDriver)
	{
		return;
	}
	NetDriver->SetWorld(GetWorld());
	NetDriver->CaptureWorldState(DeltaTime);
}

void UGameInstance::TickNetFlush()
{
	if (!NetDriver)
	{
		return;
	}
	NetDriver->TickFlush();
}

void UGameInstance::SetMapIdentifier(const FString& InMapId)
{
	MapIdentifier = LanProtocol::NormalizeMapIdentifier(InMapId);
	if (NetDriver)
	{
		NetDriver->SetMapIdentifier(MapIdentifier);
	}
}

UEngine* UGameInstance::GetEngine() const
{
	return GEngine;
}
