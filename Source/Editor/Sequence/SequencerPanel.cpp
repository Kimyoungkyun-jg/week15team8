#include "EnginePCH.h"
#include "Editor/Sequence/SequencerPanel.h"

#include "LevelSequence/LevelSequence.h"
#include "LevelSequence/LevelSequencePlayer.h"
#include "LevelSequence/LevelSequenceActor.h"
#include "MovieScene/MovieScene.h"
#include "MovieSceneTracks/MovieScene3DTransformTrack.h"
#include "MovieSceneTracks/MovieSceneFloatTrack.h"
#include "MovieSceneTracks/MovieSceneFadeTrack.h"
#include "MovieSceneTracks/MovieSceneCameraCutTrack.h"
#include "MovieSceneTracks/MovieSceneSkeletalAnimationTrack.h"
#include "MovieSceneTracks/MovieSceneEventTrack.h"
#include "MovieSceneTracks/MovieSceneSlomoTrack.h"
#include "MovieSceneTracks/MovieScenePropertyBinding.h"
#include "Animation/AnimSequenceFile.h"
#include "Asset/AssetUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/Misc/Paths.h"
#include "Input/InputSystem.h"
#include "Math/Quat.h"
#include "Render/SkeletalMesh.h"
#include "Engine/World.h"
#include "Editor/EditorUI/EditorSort.h"
#include "Engine/Level.h"
#include "Editor/EditorUI/EditorStyle.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectGlobals.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace
{
	// 100% 배율 기준 수치. 글자가 FontScaleDpi만큼 커지므로 칸도 같이 키운다 (TEAM5 EditorUIScale).
	float LabelWidth() { return EditorStyle::Scale(240.0f); }
	float RulerHeight() { return EditorStyle::Scale(24.0f); }
	float RowHeight() { return EditorStyle::Scale(22.0f); }
	float KeyRadius() { return EditorStyle::Scale(6.0f); }
	float DetailsHeight() { return EditorStyle::Scale(190.0f); }

	const ImU32 ColorKey = IM_COL32(205, 205, 205, 255);
	const ImU32 ColorKeySelected = IM_COL32(255, 200, 80, 255);
	const ImU32 ColorPlayhead = IM_COL32(230, 80, 60, 255);

	void DrawDiamond(ImDrawList* Draw, ImVec2 Center, float Radius, ImU32 Color)
	{
		Draw->AddQuadFilled({ Center.x, Center.y - Radius }, { Center.x + Radius, Center.y },
			{ Center.x, Center.y + Radius }, { Center.x - Radius, Center.y }, Color);
	}

	ULevel* GetActiveLevel(UWorld* World)
	{
		if (!World) return nullptr;
		return World->GetCurrentLevel() ? World->GetCurrentLevel() : World->GetPersistentLevel();
	}

	// 레벨 액터 이름 콤보
	bool ActorCombo(const char* Label, UWorld* World, FString& InOutName)
	{
		bool bChanged = false;
		if (ImGui::BeginCombo(Label, InOutName.empty() ? "(none)" : InOutName.c_str()))
		{
			if (ULevel* Level = GetActiveLevel(World))
			{
				TArray<AActor*> Actors;
				for (AActor* Actor : Level->GetActors())
					if (Actor && !Cast<ALevelSequenceActor>(Actor)) Actors.Add(Actor);
				EditorSort::SortByName(Actors, [](const AActor* Actor) { return Actor->GetName(); });
				for (AActor* Actor : Actors)
				{
					const FString Name = Actor->GetName();
					if (ImGui::Selectable(Name.c_str(), Name == InOutName))
					{
						InOutName = Name;
						bChanged = true;
					}
				}
			}
			ImGui::EndCombo();
		}
		return bChanged;
	}

	// 시퀀스 바인딩 콤보 (Camera Cut 대상)
	bool BindingCombo(const char* Label, UMovieScene* MovieScene, FGuid& InOutGuid)
	{
		bool bChanged = false;
		const FMovieScenePossessable* Current = MovieScene ? MovieScene->FindPossessable(InOutGuid) : nullptr;
		if (ImGui::BeginCombo(Label, Current ? Current->Name.c_str() : "(none)"))
		{
			if (MovieScene)
			{
				TArray<const FMovieScenePossessable*> Possessables;
				for (const FMovieScenePossessable& Possessable : MovieScene->GetPossessables())
					Possessables.Add(&Possessable);
				EditorSort::SortByName(Possessables, [](const FMovieScenePossessable* P) { return P->Name; });
				for (const FMovieScenePossessable* PossessablePtr : Possessables)
				{
					const FMovieScenePossessable& Possessable = *PossessablePtr;
					ImGui::PushID(Possessable.Guid.ToString().c_str());
					if (ImGui::Selectable(Possessable.Name.c_str(), Possessable.Guid == InOutGuid))
					{
						InOutGuid = Possessable.Guid;
						bChanged = true;
					}
					ImGui::PopID();
				}
			}
			ImGui::EndCombo();
		}
		return bChanged;
	}

	FString GetAnimDisplayName(const FString& Path)
	{
		if (Path.empty()) return "(none)";
		const std::filesystem::path FsPath = FPaths::FromUtf8(Path);
		const FString Stem = FPaths::ToUtf8(FsPath.stem());
		return Stem.empty() ? Path : Stem;
	}

	// 메시 폴더를 우선으로 프로젝트 콘텐츠의 애니메이션 시퀀스 목록을 모은다
	void CollectAnimSequencePaths(USkeletalMeshComponent* SkelComp, TArray<FString>& OutPaths)
	{
		OutPaths.Empty();
		std::function<void(const FString&)> TryAdd = [&OutPaths](const FString& RawPath)
		{
			if (!AnimSequenceFile::IsAnimSequencePath(RawPath)) return;
			const FString Key = FAssetUtils::GetAssetKey(RawPath);
			if (Key.empty() || OutPaths.Find(Key) >= 0) return;
			OutPaths.Add(Key);
		};

		if (SkelComp && SkelComp->GetSkeletalMesh())
		{
			FString MeshPath = FAssetUtils::ResolveAssetFilePath(SkelComp->GetSkeletalMesh()->GetPath());
			if (MeshPath.empty()) MeshPath = SkelComp->GetSkeletalMesh()->GetPath();
			const std::filesystem::path MeshDir = FPaths::FromUtf8(MeshPath).parent_path();
			std::error_code Ec;
			if (!MeshDir.empty() && std::filesystem::is_directory(MeshDir, Ec))
			{
				TArray<FString> LocalPaths;
				for (const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(MeshDir, Ec))
				{
					if (Entry.is_regular_file(Ec))
						LocalPaths.Add(FPaths::ToUtf8(Entry.path()));
				}
				EditorSort::SortByName(LocalPaths, [](const FString& Path) { return GetAnimDisplayName(Path); });
				for (const FString& Path : LocalPaths) TryAdd(Path);
			}
		}

		const std::filesystem::path ContentDir = FPaths::ProjectContentDir();
		std::error_code Ec;
		if (!ContentDir.empty() && std::filesystem::is_directory(ContentDir, Ec))
		{
			TArray<FString> AllPaths;
			for (const std::filesystem::directory_entry& Entry : std::filesystem::recursive_directory_iterator(ContentDir, Ec))
			{
				if (Entry.is_regular_file(Ec))
				{
					const FString FullPath = FPaths::ToUtf8(Entry.path());
					if (AnimSequenceFile::IsAnimSequencePath(FullPath))
						AllPaths.Add(FullPath);
				}
			}
			EditorSort::SortByName(AllPaths, [](const FString& Path) { return Path; });
			for (const FString& Path : AllPaths) TryAdd(Path);
		}
	}

	bool AnimSequenceCombo(const char* Label, USkeletalMeshComponent* SkelComp, FString& InOutPath)
	{
		bool bChanged = false;
		const FString Preview = GetAnimDisplayName(InOutPath);
		if (ImGui::BeginCombo(Label, Preview.c_str()))
		{
			TArray<FString> Paths;
			CollectAnimSequencePaths(SkelComp, Paths);
			for (int32 Index = 0; Index < Paths.Num(); ++Index)
			{
				const FString& Path = Paths[Index];
				ImGui::PushID(Index);
				const FString Display = GetAnimDisplayName(Path) + "  (" + Path + ")";
				if (ImGui::Selectable(Display.c_str(), Path == InOutPath))
				{
					InOutPath = Path;
					bChanged = true;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		return bChanged;
	}

	struct FGlobalTrackType
	{
		const char* Label;
		UClass* (*GetClass)();
	};

	const FGlobalTrackType GlobalTrackTypes[] = {
		{ "Fade",           []() { return UMovieSceneFadeTrack::StaticClass(); } },
		{ "Camera Overlay", []() { return UMovieSceneCameraOverlayTrack::StaticClass(); } },
		{ "Event",          []() { return UMovieSceneEventTrack::StaticClass(); } },
		{ "Play Rate",      []() { return UMovieSceneSlomoTrack::StaticClass(); } },
	};

	FSequencerPanel::FViewportCameraPose ReadCameraPose(const UCameraComponent* Camera)
	{
		FSequencerPanel::FViewportCameraPose Pose;
		if (!Camera) return Pose;
		Pose.Location = Camera->GetWorldLocation();
		Pose.Rotation = Camera->GetWorldRotation();
		Pose.FOV = Camera->GetFieldOfView();
		return Pose;
	}

	bool PoseNearlyEquals(const FSequencerPanel::FViewportCameraPose& A, const FSequencerPanel::FViewportCameraPose& B)
	{
		constexpr float LocEps = 1e-4f;
		constexpr float RotEps = 1e-3f;
		constexpr float FovEps = 1e-3f;
		return std::fabs(A.Location.X - B.Location.X) <= LocEps
			&& std::fabs(A.Location.Y - B.Location.Y) <= LocEps
			&& std::fabs(A.Location.Z - B.Location.Z) <= LocEps
			&& std::fabs(A.Rotation.Pitch - B.Rotation.Pitch) <= RotEps
			&& std::fabs(A.Rotation.Yaw - B.Rotation.Yaw) <= RotEps
			&& std::fabs(A.Rotation.Roll - B.Rotation.Roll) <= RotEps
			&& std::fabs(A.FOV - B.FOV) <= FovEps;
	}

	// 섹션의 모든 채널 키 프레임을 중복 없이 정렬해 수집한다
	void CollectSectionKeyFrames(UMovieSceneSection* Section, TArray<FFrameNumber>& OutFrames)
	{
		OutFrames.Empty();
		if (!Section) return;
		const int32 NumChannels = Section->GetNumChannels();
		for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
		{
			const FMovieSceneFloatChannel* Channel = Section->GetChannel(ChannelIndex);
			if (!Channel) continue;
			for (const FFrameNumber& Frame : Channel->GetTimes())
				OutFrames.Add(Frame);
		}
		if (OutFrames.IsEmpty()) return;
		std::sort(OutFrames.begin(), OutFrames.end());
		TArray<FFrameNumber> UniqueFrames;
		UniqueFrames.Reserve(OutFrames.Num());
		for (const FFrameNumber& Frame : OutFrames)
		{
			if (UniqueFrames.IsEmpty() || UniqueFrames.Last() != Frame)
				UniqueFrames.Add(Frame);
		}
		OutFrames = std::move(UniqueFrames);
	}

	// 지정 프레임에 있는 섹션 하위 채널 키를 모두 새 프레임으로 옮긴다
	FFrameNumber MoveSectionKeysAtFrame(UMovieSceneSection* Section, FFrameNumber OldFrame, FFrameNumber TargetFrame, int32 MinLimit, int32 MaxLimit)
	{
		if (!Section) return OldFrame;
		int32 ClampedMin = MinLimit;
		int32 ClampedMax = MaxLimit;
		const int32 NumChannels = Section->GetNumChannels();
		for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
		{
			const FMovieSceneFloatChannel* Channel = Section->GetChannel(ChannelIndex);
			if (!Channel) continue;
			const int32 KeyIndex = Channel->FindKey(OldFrame);
			if (KeyIndex < 0) continue;
			const TArray<FFrameNumber>& Times = Channel->GetTimes();
			if (KeyIndex > 0)
				ClampedMin = std::max(ClampedMin, Times[KeyIndex - 1].Value + 1);
			if (KeyIndex + 1 < Channel->GetNumKeys())
				ClampedMax = std::min(ClampedMax, Times[KeyIndex + 1].Value - 1);
		}
		const int32 FinalValue = std::clamp(TargetFrame.Value, ClampedMin, std::max(ClampedMin, ClampedMax));
		const FFrameNumber FinalFrame(FinalValue);
		if (FinalFrame == OldFrame) return OldFrame;

		for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
		{
			FMovieSceneFloatChannel* Channel = Section->GetChannel(ChannelIndex);
			if (!Channel) continue;
			const int32 KeyIndex = Channel->FindKey(OldFrame);
			if (KeyIndex >= 0)
				Channel->SetKeyTime(KeyIndex, FinalFrame);
		}
		return FinalFrame;
	}

	// 지정 프레임에 있는 섹션 하위 채널 키를 한 번에 지운다
	bool RemoveSectionKeysAtFrame(UMovieSceneSection* Section, FFrameNumber Frame)
	{
		if (!Section) return false;
		bool bRemoved = false;
		const int32 NumChannels = Section->GetNumChannels();
		for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
		{
			FMovieSceneFloatChannel* Channel = Section->GetChannel(ChannelIndex);
			if (!Channel) continue;
			const int32 KeyIndex = Channel->FindKey(Frame);
			if (KeyIndex >= 0)
			{
				Channel->RemoveKey(KeyIndex);
				bRemoved = true;
			}
		}
		return bRemoved;
	}

	// 섹션의 모든 채널 키를 초기화한다
	bool ClearSectionKeys(UMovieSceneSection* Section)
	{
		if (!Section) return false;
		bool bCleared = false;
		const int32 NumChannels = Section->GetNumChannels();
		for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
		{
			FMovieSceneFloatChannel* Channel = Section->GetChannel(ChannelIndex);
			if (Channel && Channel->GetNumKeys() > 0)
			{
				Channel->Reset();
				bCleared = true;
			}
		}
		return bCleared;
	}
}

FSequencerPanel::FSequencerPanel()
{
	Player = NewObject<ULevelSequencePlayer>();
	NewSequence();
}

FSequencerPanel::~FSequencerPanel()
{
	Shutdown();
}

void FSequencerPanel::Shutdown()
{
	StopPiloting(false);
	// 종료 중이라 액터를 되돌리거나 카메라를 돌려줄 필요가 없다
	if (Player) Player->DiscardStateAndStop();
	delete Player;
	Player = nullptr;
	delete Sequence;
	Sequence = nullptr;
	ClearSelection();
	World = nullptr;
}

bool FSequencerPanel::Init()
{
	return true;
}

UMovieScene* FSequencerPanel::GetMovieScene() const
{
	return Sequence ? Sequence->GetMovieScene() : nullptr;
}

void FSequencerPanel::NewSequence()
{
	StopPiloting(bWorldIsEditor);
	if (Player) Player->Stop();
	delete Sequence;
	Sequence = NewObject<ULevelSequence>();
	Sequence->Initialize();
	ClearSelection();
	ResetPlayer();
}

void FSequencerPanel::ResetPlayer()
{
	if (!Player) return;
	const FMovieSceneSequencePlaybackSettings Settings = Player->GetPlaybackSettings();
	Player->Initialize(Sequence, World, Settings);
	// 에디터 미리보기는 Stop하면 항상 원래 값으로 (UE 시퀀서를 닫을 때와 같은 결과)
	Player->bRestoreStateByDefault = true;
}

void FSequencerPanel::SetWorld(UWorld* InWorld, bool bIsEditorWorld)
{
	if (World == InWorld) return;
	StopPiloting(bWorldIsEditor);
	// 에디터 월드는 계속 살아 있으니 되돌린다. PIE 월드는 이미 지워졌을 수 있어 건드리지 않는다
	if (Player)
	{
		if (World && bWorldIsEditor) Player->Stop();
		else Player->DiscardStateAndStop();
	}
	World = InWorld;
	bWorldIsEditor = bIsEditorWorld;
	ResetPlayer();
}

void FSequencerPanel::ClearSelection()
{
	SelectedTrack = nullptr;
	SelectedBinding.Invalidate();
	SelectedChannel = SelectedKey = -1;
	bHasSelectedTrackKey = false;
	SelectedKeys.Empty();
	bMarqueeSelecting = false;
	MarqueeBaseSelection.Empty();
	bGroupDragging = false;
	GroupDragEntries.Empty();
}

bool FSequencerPanel::IsKeyInSelection(UMovieSceneTrack* Track, int32 Channel, FFrameNumber Frame) const
{
	for (const FSelectedKeyRef& Ref : SelectedKeys)
	{
		if (Ref.Track == Track && Ref.Channel == Channel && Ref.Frame == Frame)
			return true;
	}
	return false;
}

bool FSequencerPanel::IsTrackSummaryFrameSelected(UMovieSceneTrack* Track, UMovieSceneSection* Section, FFrameNumber Frame) const
{
	if (!Track || !Section) return false;
	for (const FSelectedKeyRef& Ref : SelectedKeys)
	{
		if (Ref.Track == Track && Ref.Frame == Frame)
			return true;
	}
	return false;
}

void FSequencerPanel::AddKeyToSelection(UMovieSceneTrack* Track, int32 Channel, FFrameNumber Frame)
{
	if (!Track || Channel < 0 || IsKeyInSelection(Track, Channel, Frame)) return;
	FSelectedKeyRef Ref;
	Ref.Track = Track;
	Ref.Channel = Channel;
	Ref.Frame = Frame;
	SelectedKeys.Add(Ref);
}

void FSequencerPanel::ToggleKeyInSelection(UMovieSceneTrack* Track, int32 Channel, FFrameNumber Frame)
{
	for (int32 Index = 0; Index < SelectedKeys.Num(); ++Index)
	{
		if (SelectedKeys[Index].Track == Track && SelectedKeys[Index].Channel == Channel && SelectedKeys[Index].Frame == Frame)
		{
			SelectedKeys.RemoveAt(static_cast<uint32>(Index));
			return;
		}
	}
	AddKeyToSelection(Track, Channel, Frame);
}

void FSequencerPanel::ToggleTrackSummaryInSelection(UMovieSceneTrack* Track, UMovieSceneSection* Section, FFrameNumber Frame)
{
	if (!Track || !Section) return;
	const bool bAlreadySelected = IsTrackSummaryFrameSelected(Track, Section, Frame);
	const int32 NumChannels = Section->GetNumChannels();
	if (bAlreadySelected)
	{
		for (int32 Index = SelectedKeys.Num() - 1; Index >= 0; --Index)
		{
			if (SelectedKeys[Index].Track == Track && SelectedKeys[Index].Frame == Frame)
				SelectedKeys.RemoveAt(static_cast<uint32>(Index));
		}
		return;
	}
	for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
	{
		const FMovieSceneFloatChannel* Channel = Section->GetChannel(ChannelIndex);
		if (Channel && Channel->FindKey(Frame) >= 0)
			AddKeyToSelection(Track, ChannelIndex, Frame);
	}
}

void FSequencerPanel::SelectKeysInMarquee(const TArray<FRow>& Rows, float RowsTop, float TimelineX, float MinX, float MaxX, float MinY, float MaxY, bool bAdditive)
{
	SelectedKeys = bAdditive ? MarqueeBaseSelection : TArray<FSelectedKeyRef>();
	const float Radius = KeyRadius();

	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		const FRow& Row = Rows[RowIndex];
		if (Row.Type == ERowType::Binding || !Row.Track) continue;
		const float RowY = RowsTop + RowIndex * RowHeight();
		const float CenterY = RowY + RowHeight() * 0.5f;
		if (CenterY + Radius < MinY || CenterY - Radius > MaxY) continue;

		UMovieSceneSection* KeySection = GetKeySection(Row.Track);
		if (!KeySection || KeySection->GetNumChannels() <= 0) continue;

		if (Row.Type == ERowType::Track)
		{
			TArray<FFrameNumber> SummaryFrames;
			CollectSectionKeyFrames(KeySection, SummaryFrames);
			for (const FFrameNumber& KeyFrame : SummaryFrames)
			{
				const float X = TimeToX(FrameToSeconds(KeyFrame), TimelineX);
				if (X + Radius < MinX || X - Radius > MaxX) continue;
				const int32 NumChannels = KeySection->GetNumChannels();
				for (int32 ChannelIndex = 0; ChannelIndex < NumChannels; ++ChannelIndex)
				{
					const FMovieSceneFloatChannel* Channel = KeySection->GetChannel(ChannelIndex);
					if (Channel && Channel->FindKey(KeyFrame) >= 0)
						AddKeyToSelection(Row.Track, ChannelIndex, KeyFrame);
				}
			}
		}
		else if (Row.Type == ERowType::Channel)
		{
			const FMovieSceneFloatChannel* Channel = KeySection->GetChannel(Row.Channel);
			if (!Channel) continue;
			for (const FFrameNumber& KeyFrame : Channel->GetTimes())
			{
				const float X = TimeToX(FrameToSeconds(KeyFrame), TimelineX);
				if (X + Radius < MinX || X - Radius > MaxX) continue;
				AddKeyToSelection(Row.Track, Row.Channel, KeyFrame);
			}
		}
	}
}

void FSequencerPanel::BeginGroupDrag(float StartMouseX, float TimelineX, float LengthSeconds)
{
	GroupDragEntries.Empty();
	if (SelectedKeys.IsEmpty())
	{
		bGroupDragging = false;
		return;
	}

	const int32 MinAllowed = SecondsToFrame(0.0f).Value;
	const int32 MaxAllowed = SecondsToFrame(LengthSeconds).Value;
	int32 MinDelta = std::numeric_limits<int32>::min() / 2;
	int32 MaxDelta = std::numeric_limits<int32>::max() / 2;

	for (const FSelectedKeyRef& Ref : SelectedKeys)
	{
		UMovieSceneSection* Section = GetKeySection(Ref.Track);
		const FMovieSceneFloatChannel* Channel = Section ? Section->GetChannel(Ref.Channel) : nullptr;
		if (!Channel || Channel->FindKey(Ref.Frame) < 0) continue;

		FGroupDragEntry Entry;
		Entry.Track = Ref.Track;
		Entry.Channel = Ref.Channel;
		Entry.StartFrame = Ref.Frame;
		Entry.CurrentFrame = Ref.Frame;
		GroupDragEntries.Add(Entry);

		MinDelta = std::max(MinDelta, MinAllowed - Ref.Frame.Value);
		MaxDelta = std::min(MaxDelta, MaxAllowed - Ref.Frame.Value);

		// 같은 채널의 비선택 키를 넘지 않도록 이동 범위를 제한한다
		const TArray<FFrameNumber>& Times = Channel->GetTimes();
		for (int32 Index = 0; Index < Times.Num(); ++Index)
		{
			const FFrameNumber OtherFrame = Times[Index];
			if (IsKeyInSelection(Ref.Track, Ref.Channel, OtherFrame)) continue;
			if (OtherFrame < Ref.Frame)
				MinDelta = std::max(MinDelta, (OtherFrame.Value + 1) - Ref.Frame.Value);
			else if (OtherFrame > Ref.Frame)
				MaxDelta = std::min(MaxDelta, (OtherFrame.Value - 1) - Ref.Frame.Value);
		}
	}

	if (GroupDragEntries.IsEmpty())
	{
		bGroupDragging = false;
		return;
	}
	if (MinDelta > MaxDelta)
	{
		MinDelta = 0;
		MaxDelta = 0;
	}

	bGroupDragging = true;
	GroupDragStartSeconds = XToTime(StartMouseX, TimelineX);
	GroupDragMinDelta = MinDelta;
	GroupDragMaxDelta = MaxDelta;
	GroupDragAppliedDelta = 0;
}

void FSequencerPanel::UpdateGroupDrag(float CurrentMouseX, float TimelineX)
{
	if (!bGroupDragging || GroupDragEntries.IsEmpty()) return;

	const float RawDeltaSec = XToTime(CurrentMouseX, TimelineX) - GroupDragStartSeconds;
	const float SnappedDeltaSec = SnapSeconds(RawDeltaSec);
	const int32 DesiredDelta = SecondsToFrame(SnappedDeltaSec).Value - SecondsToFrame(0.0f).Value;
	const int32 ClampedDelta = std::clamp(DesiredDelta, GroupDragMinDelta, GroupDragMaxDelta);
	const int32 StepDelta = ClampedDelta - GroupDragAppliedDelta;
	if (StepDelta == 0) return;

	// 오른쪽 이동은 내림차순 왼쪽 이동은 오름차순으로 옮겨 같은 채널 내 키 충돌을 막는다
	TArray<int32> Order;
	Order.Reserve(GroupDragEntries.Num());
	for (int32 Index = 0; Index < GroupDragEntries.Num(); ++Index)
		Order.Add(Index);
	std::sort(Order.begin(), Order.end(), [this, StepDelta](int32 A, int32 B)
	{
		if (StepDelta > 0) return GroupDragEntries[A].CurrentFrame > GroupDragEntries[B].CurrentFrame;
		return GroupDragEntries[A].CurrentFrame < GroupDragEntries[B].CurrentFrame;
	});

	for (int32 OrderIndex = 0; OrderIndex < Order.Num(); ++OrderIndex)
	{
		FGroupDragEntry& Entry = GroupDragEntries[Order[OrderIndex]];
		UMovieSceneSection* Section = GetKeySection(Entry.Track);
		FMovieSceneFloatChannel* Channel = Section ? Section->GetChannel(Entry.Channel) : nullptr;
		if (!Channel) continue;
		const int32 KeyIndex = Channel->FindKey(Entry.CurrentFrame);
		const FFrameNumber NewFrame(Entry.StartFrame.Value + ClampedDelta);
		if (KeyIndex >= 0)
		{
			Channel->SetKeyTime(KeyIndex, NewFrame);
			Entry.CurrentFrame = NewFrame;
		}
	}

	GroupDragAppliedDelta = ClampedDelta;
	SelectedKeys.Empty();
	SelectedKeys.Reserve(GroupDragEntries.Num());
	for (const FGroupDragEntry& Entry : GroupDragEntries)
	{
		FSelectedKeyRef Ref;
		Ref.Track = Entry.Track;
		Ref.Channel = Entry.Channel;
		Ref.Frame = Entry.CurrentFrame;
		SelectedKeys.Add(Ref);
	}
	Player->Refresh();
	bSyncViewportFromCamera = true;
}

void FSequencerPanel::ShiftSelectedKeysByDelta(int32 DesiredDeltaFrames, float LengthSeconds)
{
	if (SelectedKeys.IsEmpty() || DesiredDeltaFrames == 0) return;
	BeginGroupDrag(0.0f, 0.0f, LengthSeconds);
	if (!bGroupDragging) return;

	const int32 ClampedDelta = std::clamp(DesiredDeltaFrames, GroupDragMinDelta, GroupDragMaxDelta);
	if (ClampedDelta != 0)
	{
		TArray<int32> Order;
		Order.Reserve(GroupDragEntries.Num());
		for (int32 Index = 0; Index < GroupDragEntries.Num(); ++Index)
			Order.Add(Index);
		std::sort(Order.begin(), Order.end(), [this, ClampedDelta](int32 A, int32 B)
		{
			if (ClampedDelta > 0) return GroupDragEntries[A].CurrentFrame > GroupDragEntries[B].CurrentFrame;
			return GroupDragEntries[A].CurrentFrame < GroupDragEntries[B].CurrentFrame;
		});

		for (int32 OrderIndex = 0; OrderIndex < Order.Num(); ++OrderIndex)
		{
			FGroupDragEntry& Entry = GroupDragEntries[Order[OrderIndex]];
			UMovieSceneSection* Section = GetKeySection(Entry.Track);
			FMovieSceneFloatChannel* Channel = Section ? Section->GetChannel(Entry.Channel) : nullptr;
			if (!Channel) continue;
			const int32 KeyIndex = Channel->FindKey(Entry.CurrentFrame);
			const FFrameNumber NewFrame(Entry.StartFrame.Value + ClampedDelta);
			if (KeyIndex >= 0)
			{
				Channel->SetKeyTime(KeyIndex, NewFrame);
				Entry.CurrentFrame = NewFrame;
			}
		}

		SelectedKeys.Empty();
		SelectedKeys.Reserve(GroupDragEntries.Num());
		for (const FGroupDragEntry& Entry : GroupDragEntries)
		{
			FSelectedKeyRef Ref;
			Ref.Track = Entry.Track;
			Ref.Channel = Entry.Channel;
			Ref.Frame = Entry.CurrentFrame;
			SelectedKeys.Add(Ref);
		}
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
	bGroupDragging = false;
	GroupDragEntries.Empty();
}

bool FSequencerPanel::DeleteSelectedKeysGroup()
{
	if (SelectedKeys.IsEmpty()) return false;
	bool bRemoved = false;
	for (const FSelectedKeyRef& Ref : SelectedKeys)
	{
		UMovieSceneSection* Section = GetKeySection(Ref.Track);
		FMovieSceneFloatChannel* Channel = Section ? Section->GetChannel(Ref.Channel) : nullptr;
		if (!Channel) continue;
		const int32 KeyIndex = Channel->FindKey(Ref.Frame);
		if (KeyIndex >= 0)
		{
			Channel->RemoveKey(KeyIndex);
			bRemoved = true;
		}
	}
	SelectedKeys.Empty();
	SelectedKey = -1;
	bHasSelectedTrackKey = false;
	bGroupDragging = false;
	GroupDragEntries.Empty();
	if (bRemoved)
	{
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
	return bRemoved;
}

UObject* FSequencerPanel::ResolveBinding(const FGuid& Guid) const
{
	return Sequence ? Sequence->LocateBoundObject(Guid, World) : nullptr;
}

UMovieSceneSection* FSequencerPanel::GetKeySection(UMovieSceneTrack* Track) const
{
	if (!Track || Track->GetAllSections().IsEmpty()) return nullptr;
	return Track->GetAllSections()[0];
}

float FSequencerPanel::FrameToSeconds(FFrameNumber Frame) const
{
	const UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene) return 0.0f;
	return static_cast<float>(MovieScene->GetTickResolution().AsSeconds(FFrameTime(Frame - MovieScene->GetPlaybackRange().GetLowerBoundValue())));
}

FFrameNumber FSequencerPanel::SecondsToFrame(float Seconds) const
{
	const UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene) return FFrameNumber(0);
	return MovieScene->GetPlaybackRange().GetLowerBoundValue() +
		FFrameNumber(static_cast<int32>(std::lround(Seconds * MovieScene->GetTickResolution().AsDecimal())));
}

float FSequencerPanel::SnapSeconds(float Seconds) const
{
	const UMovieScene* MovieScene = GetMovieScene();
	if (!bSnap || !MovieScene) return Seconds;
	const double Rate = MovieScene->GetDisplayRate().AsDecimal();
	return static_cast<float>(std::round(Seconds * Rate) / Rate);
}

float FSequencerPanel::GetLengthSeconds() const
{
	const UMovieScene* MovieScene = GetMovieScene();
	return MovieScene ? static_cast<float>(MovieScene->GetTickResolution().AsSeconds(FFrameTime(FFrameNumber(MovieScene->GetPlaybackRange().Size())))) : 0.0f;
}

float FSequencerPanel::GetPlayheadSeconds() const
{
	return Player ? static_cast<float>(Player->GetCurrentTimeSeconds()) : 0.0f;
}

void FSequencerPanel::Tick(float DeltaTime)
{
	if (!Player || !World) return;

	// 패널이 닫히면 카메라 빙의를 해제하고 에디터 시점을 복구한다
	if (!IsOpen() && IsPiloting())
	{
		StopPiloting(bWorldIsEditor);
	}

	// UE 시퀀스 플레이어처럼 월드 시간 배율을 따른다 (Play Rate 트랙, HitStop 포함)
	if (Player->IsPlaying())
	{
		Player->Update(DeltaTime * World->GetEffectiveTimeDilation());
		bSyncViewportFromCamera = true;
	}

	UpdateCameraPiloting();

	// 빙의 중 뷰포트나 시퀀서에서 단축키로 즉시 키프레임 기록
	const bool bRenderedRecently = LastRenderedFrame >= 0 && (ImGui::GetFrameCount() - LastRenderedFrame) <= 1;
	if (bWorldIsEditor && IsOpen() && IsPiloting() && bRenderedRecently && !ImGui::GetIO().WantTextInput &&
		!ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyAlt && !ImGui::GetIO().KeyShift &&
		FInputSystem::IsKeyPressed(EKeyCode::K))
	{
		KeyPilotedCamera(true);
	}
}

void FSequencerPanel::OpenAsset(const FString& InAssetPath)
{
	if (!Player)
		return;
	StopPiloting(bWorldIsEditor);
	Player->Stop();
	std::snprintf(AssetPath, sizeof(AssetPath), "%s", InAssetPath.c_str());
	ULevelSequence* Loaded = ULevelSequence::LoadLevelSequence(AssetPath);
	if (Loaded)
	{
		delete Sequence;
		Sequence = Loaded;
		ClearSelection();
		ResetPlayer();
		SetOpen(true);
	}
}

void FSequencerPanel::OnRender()
{
	LastRenderedFrame = ImGui::GetFrameCount();
	if (!ImGui::Begin(GetPanelName(), GetOpenFlag()))
	{
		ImGui::End();
		return;
	}
	DrawToolbar();
	if (IsPiloting())
	{
		DrawPilotBar();
	}
	ImGui::Separator();

	ImGui::BeginChild("##Timeline", ImVec2(0.0f, -DetailsHeight()), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollWithMouse);
	DrawTimeline();
	ImGui::EndChild();

	ImGui::BeginChild("##Details", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
	DrawDetails();
	ImGui::EndChild();
	ImGui::End();
}

void FSequencerPanel::DrawToolbar()
{
	UMovieScene* MovieScene = GetMovieScene();
	FMovieSceneSequencePlaybackSettings& Settings = Player->GetPlaybackSettings();

	const bool bPlaying = Player->IsPlaying();
	if (ImGui::Button(bPlaying ? "Pause" : "Play", ImVec2(EditorStyle::Scale(60.0f), 0.0f)))
	{
		if (bPlaying) Player->Pause();
		else Player->Play();
	}
	ImGui::SameLine();
	if (ImGui::Button("Stop", ImVec2(EditorStyle::Scale(60.0f), 0.0f)))
	{
		Player->Stop();
		bSyncViewportFromCamera = true;
	}
	ImGui::SameLine();
	const FQualifiedFrameTime Current = Player->GetCurrentTime();
	ImGui::Text("%6.2f s  |  frame %d", GetPlayheadSeconds(), Current.Time.FloorToFrame().Value);
	ImGui::SameLine();

	float Length = GetLengthSeconds();
	ImGui::SetNextItemWidth(EditorStyle::Scale(80.0f));
	if (ImGui::DragFloat("Length", &Length, 0.1f, 0.5f, 600.0f, "%.1f s") && MovieScene)
		MovieScene->SetPlaybackRange(MovieScene->GetPlaybackRange().GetLowerBoundValue(), SecondsToFrame(Length).Value - MovieScene->GetPlaybackRange().GetLowerBoundValue().Value);
	ImGui::SameLine();
	bool bLoop = Settings.LoopCount.Value != 0;
	if (ImGui::Checkbox("Loop", &bLoop)) Settings.LoopCount.Value = bLoop ? -1 : 0;
	ImGui::SameLine();
	ImGui::Checkbox("Hold End", &Settings.bPauseAtEnd);
	ImGui::SameLine();
	ImGui::SetNextItemWidth(EditorStyle::Scale(70.0f));
	ImGui::DragFloat("Rate", &Settings.PlayRate, 0.05f, 0.1f, 4.0f, "%.2f");
	ImGui::SameLine();
	ImGui::Checkbox("Snap", &bSnap);

	if (ImGui::Button("+ Actor")) ImGui::OpenPopup("AddActor");
	DrawAddActorPopup();
	ImGui::SameLine();
	ImGui::BeginDisabled(!bWorldIsEditor || !World || !MovieScene);
	if (ImGui::Button("+ Camera")) CreateAndPilotCamera();
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("Spawn a camera at the current viewport, bind it, and start piloting");
	ImGui::SameLine();
	if (ImGui::Button("+ Track")) ImGui::OpenPopup("AddTrack");
	DrawAddTrackPopup();
	ImGui::SameLine();
	const bool bCanKey = SelectedTrack != nullptr || IsPiloting();
	ImGui::BeginDisabled(!bCanKey);
	if (ImGui::Button("Key"))
	{
		if (IsPiloting() && (!SelectedTrack || (MovieScene && SelectedTrack == MovieScene->GetCameraCutTrack())))
			KeyPilotedCamera(true);
		else
			KeySelectedTrack();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::Checkbox("Auto Key", &bAutoKey);
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("Automatically record keyframes when moving a piloted camera");
	ImGui::SameLine();
	ImGui::TextDisabled("|");
	ImGui::SameLine();
	if (ImGui::Button("New")) NewSequence();
	ImGui::SameLine();
	ImGui::SetNextItemWidth(EditorStyle::Scale(260.0f));
	ImGui::InputText("##AssetPath", AssetPath, sizeof(AssetPath));
	ImGui::SameLine();
	if (ImGui::Button("Save") && !Sequence->SaveToFile(AssetPath))
		KRS_LOG(Warning, "Sequence save failed: {}", AssetPath);
	ImGui::SameLine();
	if (ImGui::Button("Load"))
	{
		StopPiloting(bWorldIsEditor);
		Player->Stop();
		ULevelSequence* Loaded = ULevelSequence::LoadLevelSequence(AssetPath);
		if (Loaded)
		{
			delete Sequence;
			Sequence = Loaded;
			ClearSelection();
			ResetPlayer();
		}
	}
	ImGui::SameLine();
	// 저장한 시퀀스를 재생하는 ALevelSequenceActor를 에디터 월드에 놓는다 (PIE 시작 때 자동 재생)
	ImGui::BeginDisabled(!bWorldIsEditor || !World);
	if (ImGui::Button("Place Actor"))
	{
		Sequence->SaveToFile(AssetPath);
		if (ALevelSequenceActor* Actor = World->SpawnActor<ALevelSequenceActor>())
		{
			Actor->LevelSequenceAsset = AssetPath;
			Actor->bDestroyOnFinished = true;
		}
	}
	ImGui::EndDisabled();
}

void FSequencerPanel::DrawAddActorPopup()
{
	if (!ImGui::BeginPopup("AddActor")) return;
	ImGui::SetNextItemWidth(EditorStyle::Scale(200.0f));
	ActorCombo("Actor", World, AddActorName);
	ImGui::BeginDisabled(AddActorName.empty());
	if (ImGui::Button("Add to Sequence"))
	{
		// UE "Actor To Sequencer": Possessable 바인딩 + 기본 Transform 트랙
		UMovieScene* MovieScene = GetMovieScene();
		AActor* Actor = nullptr;
		if (ULevel* Level = GetActiveLevel(World))
			for (AActor* Candidate : Level->GetActors())
				if (Candidate && Candidate->GetName() == AddActorName) { Actor = Candidate; break; }
		if (MovieScene && Actor)
		{
			const FGuid Guid = MovieScene->AddPossessable(AddActorName, Actor->GetClass());
			Sequence->BindPossessableObject(Guid, *Actor, World);
			MovieScene->AddTrack<UMovieScene3DTransformTrack>(Guid);
			if (MovieSceneHelpers::SkeletalMeshComponentFromRuntimeObject(Actor))
				MovieScene->AddTrack<UMovieSceneSkeletalAnimationTrack>(Guid);
			SelectedBinding = Guid;
		}
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::EndPopup();
}

void FSequencerPanel::DrawAddTrackPopup()
{
	if (!ImGui::BeginPopup("AddTrack")) return;
	UMovieScene* MovieScene = GetMovieScene();
	ImGui::BeginDisabled(MovieScene && MovieScene->GetCameraCutTrack());
	if (ImGui::MenuItem("Camera Cut") && MovieScene)
		SelectedTrack = MovieScene->AddCameraCutTrack(UMovieSceneCameraCutTrack::StaticClass());
	ImGui::EndDisabled();
	for (const FGlobalTrackType& Type : GlobalTrackTypes)
	{
		if (ImGui::MenuItem(Type.Label) && MovieScene)
		{
			SelectedTrack = MovieScene->AddTrack(Type.GetClass());
			SelectedBinding.Invalidate();
			SelectedChannel = SelectedKey = -1;
			bHasSelectedTrackKey = false;
		}
	}
	ImGui::EndPopup();
}

void FSequencerPanel::KeySelectedTrack()
{
	UMovieSceneSection* Section = GetKeySection(SelectedTrack);
	if (!Section) return;
	UObject* BoundObject = SelectedBinding.IsValid() ? ResolveBinding(SelectedBinding) : nullptr;
	Section->KeyCurrentValues(SecondsToFrame(SnapSeconds(GetPlayheadSeconds())), *Player, BoundObject);
	Player->Refresh();
	bSyncViewportFromCamera = true;
}

UCameraComponent* FSequencerPanel::FindCameraForBinding(const FGuid& BindingGuid) const
{
	if (!BindingGuid.IsValid()) return nullptr;
	return MovieSceneHelpers::CameraComponentFromRuntimeObject(ResolveBinding(BindingGuid));
}

FGuid FSequencerPanel::FindActiveCameraCutBinding() const
{
	const UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene) return FGuid();
	const UMovieSceneCameraCutTrack* CutTrack = Cast<UMovieSceneCameraCutTrack>(MovieScene->GetCameraCutTrack());
	if (!CutTrack || CutTrack->bIsEvalDisabled) return FGuid();

	const FFrameNumber CurrentFrame = SecondsToFrame(GetPlayheadSeconds());
	for (UMovieSceneSection* Section : CutTrack->GetAllSections())
	{
		if (!Section || !Section->IsActive()) continue;
		if (!Section->GetRange().Contains(CurrentFrame)) continue;
		const UMovieSceneCameraCutSection* Cut = static_cast<UMovieSceneCameraCutSection*>(Section);
		if (Cut->GetCameraBindingID().IsValid())
			return Cut->GetCameraBindingID().GetGuid();
	}
	return FGuid();
}

FGuid FSequencerPanel::GetActivePilotedBinding() const
{
	if (PilotedBinding.IsValid()) return PilotedBinding;
	if (bPilotCameraCut) return FindActiveCameraCutBinding();
	return FGuid();
}

UCameraComponent* FSequencerPanel::GetActivePilotedCamera() const
{
	const FGuid TargetGuid = GetActivePilotedBinding();
	if (UCameraComponent* Camera = FindCameraForBinding(TargetGuid))
		return Camera;
	if (bPilotCameraCut && Player)
		return Player->GetActiveCameraComponent();
	return nullptr;
}

void FSequencerPanel::WriteCameraPoseToViewport(const FViewportCameraPose& Pose, UCameraComponent* FallbackCamera) const
{
	if (WriteViewportPose)
	{
		WriteViewportPose(Pose);
		return;
	}
	if (PilotCamera && FallbackCamera)
		PilotCamera(FallbackCamera);
}

void FSequencerPanel::StartPilotingBinding(const FGuid& BindingGuid)
{
	if (!bWorldIsEditor || !World || !BindingGuid.IsValid()) return;
	UCameraComponent* Camera = FindCameraForBinding(BindingGuid);
	if (!Camera) return;

	if (!IsPiloting() && ReadViewportPose)
	{
		bHasSavedViewportPose = ReadViewportPose(SavedViewportPose);
	}
	PilotedBinding = BindingGuid;
	bPilotCameraCut = false;
	LastSyncedCamera = nullptr;
	bSyncViewportFromCamera = true;

	// 바인딩의 트랜스폼 트랙을 우선 선택해 키 편집을 쉽게 한다
	if (UMovieScene* MovieScene = GetMovieScene())
	{
		if (FMovieSceneBinding* Binding = MovieScene->FindBinding(BindingGuid))
		{
			SelectedBinding = BindingGuid;
			SelectedTrack = nullptr;
			SelectedChannel = SelectedKey = -1;
			bHasSelectedTrackKey = false;
			for (UMovieSceneTrack* Track : Binding->GetTracks())
			{
				if (Cast<UMovieScene3DTransformTrack>(Track))
				{
					SelectedTrack = Track;
					break;
				}
			}
		}
	}

	const FViewportCameraPose CamPose = ReadCameraPose(Camera);
	WriteCameraPoseToViewport(CamPose, Camera);
	LastViewportPose = CamPose;
	LastCameraPose = CamPose;
	LastSyncedCamera = Camera;
	bSyncViewportFromCamera = false;
}

void FSequencerPanel::StartPilotingCameraCut()
{
	if (!bWorldIsEditor || !World) return;
	if (!IsPiloting() && ReadViewportPose)
	{
		bHasSavedViewportPose = ReadViewportPose(SavedViewportPose);
	}
	PilotedBinding.Invalidate();
	bPilotCameraCut = true;
	LastSyncedCamera = nullptr;
	bSyncViewportFromCamera = true;

	if (UCameraComponent* Camera = GetActivePilotedCamera())
	{
		const FViewportCameraPose CamPose = ReadCameraPose(Camera);
		WriteCameraPoseToViewport(CamPose, Camera);
		LastViewportPose = CamPose;
		LastCameraPose = CamPose;
		LastSyncedCamera = Camera;
		bSyncViewportFromCamera = false;
	}
}

void FSequencerPanel::StopPiloting(bool bRestoreViewport)
{
	const bool bWasPiloting = IsPiloting();
	PilotedBinding.Invalidate();
	bPilotCameraCut = false;
	LastSyncedCamera = nullptr;
	bSyncViewportFromCamera = false;

	if (bWasPiloting && bRestoreViewport && bHasSavedViewportPose && WriteViewportPose)
	{
		WriteViewportPose(SavedViewportPose);
	}
	bHasSavedViewportPose = false;
}

void FSequencerPanel::ApplyViewportPoseToPilotedObject(UObject* BoundObject, UCameraComponent* Camera, const FViewportCameraPose& Pose) const
{
	if (!Camera) return;
	USceneComponent* Root = MovieSceneHelpers::SceneComponentFromBoundObject(BoundObject);
	if (Root && Root != Camera)
	{
		// 카메라가 루트의 자식 컴포넌트일 때 루트를 역산해 카메라가 뷰포트 위치와 일치하게 맞춘다
		const FVector RootLoc = Root->GetWorldLocation();
		const FQuat RootQuat = Root->GetWorldRotation().Quaternion();
		const FVector CamLoc = Camera->GetWorldLocation();
		const FQuat CamQuat = Camera->GetWorldRotation().Quaternion();

		const FQuat RelCamQuat = RootQuat.Inverse() * CamQuat;
		const FVector RelCamLoc = RootQuat.Inverse().RotateVector(CamLoc - RootLoc);
		const FQuat TargetCamQuat = Pose.Rotation.Quaternion();
		const FQuat NewRootQuat = (TargetCamQuat * RelCamQuat.Inverse()).Normalized();
		const FVector NewRootLoc = Pose.Location - NewRootQuat.RotateVector(RelCamLoc);
		Root->SetWorldLocationAndRotation(NewRootLoc, NewRootQuat.ToFRotator(), false);
	}
	else
	{
		Camera->SetWorldLocationAndRotation(Pose.Location, Pose.Rotation, false);
	}
	if (World)
	{
		World->GetScene().UpdateAllTransforms();
	}
}

void FSequencerPanel::UpdateCameraPiloting()
{
	if (!bWorldIsEditor || !World || !Player) return;

	if (!IsPiloting())
	{
		// 에디터 월드: Camera Cut 카메라를 뷰포트가 따라간다 (PIE는 플레이어가 게임 뷰포트를 바꾼다)
		if (Player->GetPlaybackStatus() != EMovieScenePlayerStatus::Stopped)
		{
			if (UCameraComponent* Camera = Player->GetActiveCameraComponent())
			{
				WriteCameraPoseToViewport(ReadCameraPose(Camera), Camera);
			}
		}
		return;
	}

	const FGuid ActiveGuid = GetActivePilotedBinding();
	UObject* BoundObject = ActiveGuid.IsValid() ? ResolveBinding(ActiveGuid) : nullptr;
	UCameraComponent* Camera = GetActivePilotedCamera();
	if (!Camera)
	{
		if (PilotedBinding.IsValid())
			StopPiloting(true);
		LastSyncedCamera = nullptr;
		return;
	}

	const FViewportCameraPose CamPose = ReadCameraPose(Camera);
	FViewportCameraPose ViewPose;
	const bool bHasViewPose = ReadViewportPose && ReadViewportPose(ViewPose);

	// 재생 중이거나 타임라인 평가 직후 또는 카메라 교체 시 카메라가 뷰포트를 구동한다
	if (Player->IsPlaying() || bSyncViewportFromCamera || Camera != LastSyncedCamera || !bHasViewPose)
	{
		WriteCameraPoseToViewport(CamPose, Camera);
		LastViewportPose = CamPose;
		LastCameraPose = CamPose;
		LastSyncedCamera = Camera;
		bSyncViewportFromCamera = false;
		return;
	}

	const bool bViewportMoved = !PoseNearlyEquals(ViewPose, LastViewportPose);
	const bool bCameraChanged = !PoseNearlyEquals(CamPose, LastCameraPose);

	if (bViewportMoved)
	{
		ApplyViewportPoseToPilotedObject(BoundObject, Camera, ViewPose);
		if (bAutoKey)
		{
			KeyPilotedCamera(false);
		}
		LastViewportPose = ViewPose;
		LastCameraPose = ReadCameraPose(Camera);
	}
	else if (bCameraChanged)
	{
		// 디테일 패널이나 기즈모 등 외부 변경을 뷰포트에 반영한다
		WriteCameraPoseToViewport(CamPose, Camera);
		LastViewportPose = CamPose;
		LastCameraPose = CamPose;
	}
}

void FSequencerPanel::KeyPilotedCamera(bool bRefreshPlayer)
{
	UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene || !Player) return;

	const FGuid TargetGuid = GetActivePilotedBinding();
	if (!TargetGuid.IsValid()) return;
	UObject* BoundObject = ResolveBinding(TargetGuid);
	if (!BoundObject) return;

	FMovieSceneBinding* Binding = MovieScene->FindBinding(TargetGuid);
	if (!Binding) return;

	UMovieScene3DTransformTrack* TransformTrack = nullptr;
	for (UMovieSceneTrack* Track : Binding->GetTracks())
	{
		if (UMovieScene3DTransformTrack* Candidate = Cast<UMovieScene3DTransformTrack>(Track))
		{
			TransformTrack = Candidate;
			break;
		}
	}
	if (!TransformTrack)
	{
		TransformTrack = MovieScene->AddTrack<UMovieScene3DTransformTrack>(TargetGuid);
	}

	const float KeySeconds = SnapSeconds(GetPlayheadSeconds());
	const FFrameNumber KeyFrame = SecondsToFrame(KeySeconds);

	// 트랜스폼 트랙과 플로트 프로퍼티 트랙을 함께 키프레임 기록한다
	for (UMovieSceneTrack* Track : Binding->GetTracks())
	{
		if (!Track || Track->bIsEvalDisabled) continue;
		if (!Cast<UMovieScene3DTransformTrack>(Track) && !Cast<UMovieSceneFloatTrack>(Track)) continue;
		if (UMovieSceneSection* Section = GetKeySection(Track))
		{
			Section->KeyCurrentValues(KeyFrame, *Player, BoundObject);
		}
	}

	if (bRefreshPlayer)
	{
		if (bSnap && std::fabs(KeySeconds - GetPlayheadSeconds()) > 1e-4f)
		{
			Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(KeySeconds, EUpdatePositionMethod::Jump));
		}
		else
		{
			Player->Refresh();
		}
		if (UCameraComponent* Camera = GetActivePilotedCamera())
		{
			LastCameraPose = ReadCameraPose(Camera);
		}
	}
}

void FSequencerPanel::CreateAndPilotCamera()
{
	UMovieScene* MovieScene = GetMovieScene();
	if (!bWorldIsEditor || !World || !Sequence || !MovieScene) return;

	FViewportCameraPose StartPose;
	const bool bHasPose = ReadViewportPose && ReadViewportPose(StartPose);

	ACameraActor* CameraActor = World->SpawnActor<ACameraActor>();
	if (!CameraActor) return;

	if (UCameraComponent* CameraComp = CameraActor->GetCameraComponent())
	{
		CameraComp->SetExternalInputManaged(true);
		if (bHasPose)
		{
			CameraComp->SetWorldLocationAndRotation(StartPose.Location, StartPose.Rotation, false);
			CameraComp->SetFieldOfView(StartPose.FOV);
		}
	}
	World->GetScene().UpdateAllTransforms();

	const FGuid Guid = MovieScene->AddPossessable(CameraActor->GetName(), CameraActor->GetClass());
	Sequence->BindPossessableObject(Guid, *CameraActor, World);
	UMovieScene3DTransformTrack* TransformTrack = MovieScene->AddTrack<UMovieScene3DTransformTrack>(Guid);

	UMovieSceneCameraCutTrack* CutTrack = Cast<UMovieSceneCameraCutTrack>(MovieScene->GetCameraCutTrack());
	if (!CutTrack)
	{
		CutTrack = Cast<UMovieSceneCameraCutTrack>(MovieScene->AddCameraCutTrack(UMovieSceneCameraCutTrack::StaticClass()));
	}
	if (CutTrack && CutTrack->GetAllSections().IsEmpty())
	{
		CutTrack->AddNewCameraCut(FMovieSceneObjectBindingID(Guid), SecondsToFrame(SnapSeconds(GetPlayheadSeconds())));
	}

	SelectedBinding = Guid;
	SelectedTrack = TransformTrack;
	SelectedChannel = SelectedKey = -1;
	bHasSelectedTrackKey = false;
	StartPilotingBinding(Guid);
}

void FSequencerPanel::DrawPilotBar()
{
	UMovieScene* MovieScene = GetMovieScene();
	const FGuid ActiveGuid = GetActivePilotedBinding();
	const FMovieScenePossessable* Possessable = (MovieScene && ActiveGuid.IsValid()) ? MovieScene->FindPossessable(ActiveGuid) : nullptr;
	UCameraComponent* Camera = GetActivePilotedCamera();

	ImGui::Separator();
	const ImVec4 AccentVec = EditorColor::ToVec4(EditorColor::AccentText);
	if (bPilotCameraCut)
	{
		ImGui::TextColored(AccentVec, "Piloting Cut: %s", Possessable ? Possessable->Name.c_str() : "(no active cut)");
	}
	else
	{
		ImGui::TextColored(AccentVec, "Piloting: %s", Possessable ? Possessable->Name.c_str() : "(missing)");
	}

	ImGui::SameLine();
	ImGui::BeginDisabled(!Camera || !ActiveGuid.IsValid());
	ImGui::PushStyleColor(ImGuiCol_Button, EditorColor::ToVec4(EditorColor::Accent));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, EditorColor::ToVec4(EditorColor::AccentHover));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, EditorColor::ToVec4(EditorColor::AccentActive));
	if (ImGui::Button("Key Cam (K)"))
	{
		KeyPilotedCamera(true);
	}
	ImGui::PopStyleColor(3);

	if (Camera)
	{
		ImGui::SameLine();
		float FOV = Camera->GetFieldOfView();
		ImGui::SetNextItemWidth(EditorStyle::Scale(95.0f));
		if (ImGui::DragFloat("##PilotFOV", &FOV, 0.2f, 10.0f, 170.0f, "FOV %.1f"))
		{
			Camera->SetFieldOfView(FOV);
			const FViewportCameraPose CamPose = ReadCameraPose(Camera);
			WriteCameraPoseToViewport(CamPose, Camera);
			LastViewportPose = CamPose;
			LastCameraPose = CamPose;
			if (bAutoKey)
			{
				KeyPilotedCamera(false);
			}
		}

		bool bHasFovTrack = false;
		if (MovieScene && ActiveGuid.IsValid())
		{
			if (const FMovieSceneBinding* Binding = MovieScene->FindBinding(ActiveGuid))
			{
				for (UMovieSceneTrack* Track : Binding->GetTracks())
				{
					const UMovieScenePropertyTrack* PropTrack = Cast<UMovieScenePropertyTrack>(Track);
					if (PropTrack && PropTrack->GetPropertyBinding().PropertyName == "FieldOfView")
					{
						bHasFovTrack = true;
						break;
					}
				}
			}
		}
		if (!bHasFovTrack && MovieScene && ActiveGuid.IsValid())
		{
			ImGui::SameLine();
			if (ImGui::Button("+ FOV Track"))
			{
				UMovieSceneTrack* Track = MovieScene->AddTrack(UMovieSceneFloatTrack::StaticClass(), ActiveGuid);
				if (UMovieScenePropertyTrack* PropTrack = Cast<UMovieScenePropertyTrack>(Track))
				{
					PropTrack->SetPropertyNameAndPath("FieldOfView");
				}
			}
		}
	}
	ImGui::EndDisabled();

	ImGui::SameLine();
	if (ImGui::Button("Eject"))
	{
		StopPiloting(true);
	}
}

void FSequencerPanel::BuildRows(TArray<FRow>& OutRows) const
{
	const UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene) return;
	std::function<void(UMovieSceneTrack*, const FGuid&)> AddTrackRows = [&OutRows, this](UMovieSceneTrack* Track, const FGuid& Binding)
	{
		FRow Header;
		Header.Type = ERowType::Track;
		Header.Track = Track;
		Header.Binding = Binding;
		OutRows.Add(Header);
		UMovieSceneSection* Section = GetKeySection(Track);
		if (!Track->bExpanded || !Section) return;
		for (int32 Channel = 0; Channel < Section->GetNumChannels(); ++Channel)
		{
			FRow Row = Header;
			Row.Type = ERowType::Channel;
			Row.Channel = Channel;
			OutRows.Add(Row);
		}
	};

	if (UMovieSceneTrack* Cut = MovieScene->GetCameraCutTrack()) AddTrackRows(Cut, FGuid());
	for (UMovieSceneTrack* Track : MovieScene->GetTracks()) AddTrackRows(Track, FGuid());
	for (const FMovieSceneBinding& Binding : MovieScene->GetBindings())
	{
		FRow Row;
		Row.Type = ERowType::Binding;
		Row.Binding = Binding.GetObjectGuid();
		OutRows.Add(Row);
		for (UMovieSceneTrack* Track : Binding.GetTracks()) AddTrackRows(Track, Binding.GetObjectGuid());
	}
}

void FSequencerPanel::DrawTimeline()
{
	UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene) return;

	ImDrawList* Draw = ImGui::GetWindowDrawList();
	const ImGuiIO& IO = ImGui::GetIO();
	const ImVec2 Origin = ImGui::GetCursorScreenPos();
	const float Width = ImGui::GetContentRegionAvail().x;
	const float TimelineX = Origin.x + LabelWidth();
	const float EndX = Origin.x + std::max(Width, LabelWidth() + EditorStyle::Scale(50.0f));
	const float Length = GetLengthSeconds();

	// 줌(Ctrl+휠, 마우스 아래 시간 고정) · 팬(Shift+휠)
	if (ImGui::IsWindowHovered() && IO.MouseWheel != 0.0f)
	{
		if (IO.KeyCtrl)
		{
			const float MouseTime = XToTime(IO.MousePos.x, TimelineX);
			PixelsPerSecond = std::clamp(PixelsPerSecond * (IO.MouseWheel > 0.0f ? 1.15f : 1.0f / 1.15f), 10.0f, 2000.0f);
			ViewStart = MouseTime - (IO.MousePos.x - TimelineX) / PixelsPerSecond;
		}
		else if (IO.KeyShift)
		{
			ViewStart -= IO.MouseWheel * EditorStyle::Scale(40.0f) / PixelsPerSecond;
		}
		ViewStart = std::max(ViewStart, 0.0f);
	}

	TArray<FRow> Rows;
	BuildRows(Rows);

	// 눈금자
	Draw->AddRectFilled({ TimelineX, Origin.y }, { EndX, Origin.y + RulerHeight() }, IM_COL32(40, 44, 48, 255));
	const float Steps[] = { 1.0f / 30.0f, 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 30.0f };
	float Step = Steps[IM_ARRAYSIZE(Steps) - 1];
	for (float Candidate : Steps)
		if (Candidate * PixelsPerSecond >= EditorStyle::Scale(60.0f)) { Step = Candidate; break; }
	for (float T = std::floor(ViewStart / Step) * Step; TimeToX(T, TimelineX) < EndX; T += Step)
	{
		const float X = TimeToX(T, TimelineX);
		if (X < TimelineX) continue;
		Draw->AddLine({ X, Origin.y + RulerHeight() - EditorStyle::Scale(6.0f) }, { X, Origin.y + RulerHeight() }, IM_COL32(150, 150, 150, 255));
		char Label[16];
		std::snprintf(Label, sizeof(Label), "%.2f", T);
		Draw->AddText({ X + EditorStyle::Scale(3.0f), Origin.y + EditorStyle::Scale(3.0f) }, IM_COL32(190, 190, 190, 255), Label);
	}
	ImGui::SetCursorScreenPos({ TimelineX, Origin.y });
	ImGui::InvisibleButton("##Ruler", { EndX - TimelineX, RulerHeight() });
	if (ImGui::IsItemActive())
	{
		const float Seconds = SnapSeconds(std::clamp(XToTime(IO.MousePos.x, TimelineX), 0.0f, Length));
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Seconds, EUpdatePositionMethod::Scrub));
		bSyncViewportFromCamera = true;
	}

	const float RowsTop = Origin.y + RulerHeight();
	UMovieSceneTrack* PendingDeleteTrack = nullptr;
	FGuid PendingDeleteBinding;
	FGuid PendingTrackBinding;
	UClass* PendingTrackClass = nullptr;
	bool bAnyKeyItemInteracted = false;

	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		const FRow& Row = Rows[RowIndex];
		const float Y = RowsTop + RowIndex * RowHeight();
		const bool bRowSelected = Row.Type != ERowType::Binding && Row.Track == SelectedTrack && Row.Channel == SelectedChannel;
		const ImU32 Background = bRowSelected ? IM_COL32(45, 70, 90, 255)
			: Row.Type == ERowType::Binding ? IM_COL32(44, 40, 34, 255)
			: Row.Type == ERowType::Track ? IM_COL32(34, 37, 40, 255) : IM_COL32(26, 28, 30, 255);
		Draw->AddRectFilled({ Origin.x, Y }, { EndX, Y + RowHeight() }, Background);

		const bool bHasBindingCamera = Row.Type == ERowType::Binding && FindCameraForBinding(Row.Binding) != nullptr;
		const bool bIsCameraCutRow = Row.Type == ERowType::Track && Row.Track == MovieScene->GetCameraCutTrack();
		const bool bShowPilotButton = bWorldIsEditor && (bHasBindingCamera || bIsCameraCutRow);
		const float PilotButtonWidth = bShowPilotButton ? EditorStyle::Scale(48.0f) : 0.0f;
		const float PilotButtonPad = bShowPilotButton ? EditorStyle::Scale(4.0f) : 0.0f;
		const float LabelClickWidth = std::max(EditorStyle::Scale(20.0f), LabelWidth() - PilotButtonWidth - PilotButtonPad * 2.0f);

		ImGui::PushID(RowIndex);
		ImGui::SetCursorScreenPos({ Origin.x, Y });
		const bool bLabelClicked = ImGui::InvisibleButton("##Label", { LabelClickWidth, RowHeight() });

		char Label[160];
		if (Row.Type == ERowType::Binding)
		{
			const FMovieScenePossessable* Possessable = MovieScene->FindPossessable(Row.Binding);
			const bool bResolved = ResolveBinding(Row.Binding) != nullptr;
			const bool bRowPiloting = PilotedBinding.IsValid() && PilotedBinding == Row.Binding;
			std::snprintf(Label, sizeof(Label), "%s%s", Possessable ? Possessable->Name.c_str() : "?", bResolved ? "" : "  (missing)");
			Draw->PushClipRect({ Origin.x, Y }, { Origin.x + LabelClickWidth, Y + RowHeight() }, true);
			Draw->AddText({ Origin.x + 6.0f, Y + 4.0f }, bResolved ? IM_COL32(240, 220, 170, 255) : IM_COL32(230, 110, 90, 255), Label);
			Draw->PopClipRect();
			if (bLabelClicked) { ClearSelection(); SelectedBinding = Row.Binding; }
			if (ImGui::BeginPopupContextItem("##BindingMenu"))
			{
				if (bWorldIsEditor && bHasBindingCamera)
				{
					if (ImGui::MenuItem(bRowPiloting ? "Stop Piloting" : "Pilot Camera"))
					{
						if (bRowPiloting) StopPiloting(true);
						else StartPilotingBinding(Row.Binding);
					}
					if (bRowPiloting && ImGui::MenuItem("Key Camera (K)"))
					{
						KeyPilotedCamera(true);
					}
					ImGui::Separator();
				}
				if (ImGui::MenuItem("Add Transform Track")) { PendingTrackBinding = Row.Binding; PendingTrackClass = UMovieScene3DTransformTrack::StaticClass(); }
				if (MovieSceneHelpers::SkeletalMeshComponentFromRuntimeObject(ResolveBinding(Row.Binding)))
				{
					if (ImGui::MenuItem("Add Animation Track"))
					{
						PendingTrackBinding = Row.Binding;
						PendingTrackClass = UMovieSceneSkeletalAnimationTrack::StaticClass();
					}
				}
				ImGui::SetNextItemWidth(EditorStyle::Scale(140.0f));
				ImGui::InputText("##Property", PropertyNameBuffer, sizeof(PropertyNameBuffer));
				ImGui::SameLine();
				if (ImGui::MenuItem("Add Float Track")) { PendingTrackBinding = Row.Binding; PendingTrackClass = UMovieSceneFloatTrack::StaticClass(); }
				ImGui::Separator();
				if (ImGui::MenuItem("Remove Binding")) PendingDeleteBinding = Row.Binding;
				ImGui::EndPopup();
			}
			if (bShowPilotButton)
			{
				ImGui::SetCursorScreenPos({ Origin.x + LabelWidth() - PilotButtonWidth - PilotButtonPad, Y + EditorStyle::Scale(1.0f) });
				if (bRowPiloting)
				{
					ImGui::PushStyleColor(ImGuiCol_Button, EditorColor::ToVec4(EditorColor::Accent));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, EditorColor::ToVec4(EditorColor::AccentHover));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, EditorColor::ToVec4(EditorColor::AccentActive));
				}
				if (ImGui::Button(bRowPiloting ? "Eject##Pilot" : "Pilot##Pilot", { PilotButtonWidth, RowHeight() - EditorStyle::Scale(2.0f) }))
				{
					if (bRowPiloting) StopPiloting(true);
					else StartPilotingBinding(Row.Binding);
				}
				if (bRowPiloting) ImGui::PopStyleColor(3);
			}
			ImGui::PopID();
			continue;
		}

		UMovieSceneTrack* Track = Row.Track;
		UMovieSceneSection* KeySection = GetKeySection(Track);
		const float Indent = Row.Binding.IsValid() ? EditorStyle::Scale(14.0f) : 0.0f;
		if (bLabelClicked)
		{
			SelectedKeys.Empty();
			SelectedTrack = Track;
			SelectedBinding = Row.Binding;
			SelectedChannel = Row.Channel;
			SelectedKey = -1;
			bHasSelectedTrackKey = false;
			if (Row.Type == ERowType::Track && IO.MousePos.x < Origin.x + Indent + EditorStyle::Scale(18.0f)) Track->bExpanded = !Track->bExpanded;
		}
		if (Row.Type == ERowType::Track)
		{
			const bool bHasChannels = KeySection && KeySection->GetNumChannels() > 0;
			std::snprintf(Label, sizeof(Label), "%s %s%s", bHasChannels ? (Track->bExpanded ? "v" : ">") : " ",
				Track->GetDisplayName(), Track->bIsEvalDisabled ? "  [M]" : "");
			if (ImGui::BeginPopupContextItem("##TrackMenu"))
			{
				ImGui::MenuItem("Mute", nullptr, &Track->bIsEvalDisabled);
				if (bHasChannels)
				{
					ImGui::Separator();
					if (ImGui::MenuItem("Delete Keys at Playhead"))
					{
						if (RemoveSectionKeysAtFrame(KeySection, SecondsToFrame(SnapSeconds(GetPlayheadSeconds()))))
						{
							bHasSelectedTrackKey = false;
							SelectedKey = -1;
							Player->Refresh();
							bSyncViewportFromCamera = true;
						}
					}
					if (ImGui::MenuItem("Clear All Keys"))
					{
						if (ClearSectionKeys(KeySection))
						{
							bHasSelectedTrackKey = false;
							SelectedKey = -1;
							Player->Refresh();
							bSyncViewportFromCamera = true;
						}
					}
				}
				ImGui::Separator();
				if (ImGui::MenuItem("Delete Track")) PendingDeleteTrack = Track;
				ImGui::EndPopup();
			}
		}
		else
		{
			std::snprintf(Label, sizeof(Label), "      %s", KeySection ? KeySection->GetChannelName(Row.Channel) : "");
		}
		Draw->PushClipRect({ Origin.x, Y }, { Origin.x + LabelClickWidth, Y + RowHeight() }, true);
		Draw->AddText({ Origin.x + EditorStyle::Scale(6.0f) + Indent, Y + (RowHeight() - ImGui::GetFontSize()) * 0.5f }, Track->bIsEvalDisabled ? IM_COL32(120, 120, 120, 255) : IM_COL32(220, 220, 220, 255), Label);
		Draw->PopClipRect();

		if (bShowPilotButton && bIsCameraCutRow)
		{
			ImGui::SetCursorScreenPos({ Origin.x + LabelWidth() - PilotButtonWidth - PilotButtonPad, Y + EditorStyle::Scale(1.0f) });
			if (bPilotCameraCut)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, EditorColor::ToVec4(EditorColor::Accent));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, EditorColor::ToVec4(EditorColor::AccentHover));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, EditorColor::ToVec4(EditorColor::AccentActive));
			}
			if (ImGui::Button(bPilotCameraCut ? "Eject##CutPilot" : "Pilot##CutPilot", { PilotButtonWidth, RowHeight() - EditorStyle::Scale(2.0f) }))
			{
				if (bPilotCameraCut) StopPiloting(true);
				else StartPilotingCameraCut();
			}
			if (bPilotCameraCut) ImGui::PopStyleColor(3);
		}

		Draw->PushClipRect({ TimelineX, Y }, { EndX, Y + RowHeight() }, true);

		if (Row.Type == ERowType::Track)
		{
			// 섹션 막대 (열린 쪽은 재생 범위 끝까지)
			int32 SectionIndex = 0;
			for (UMovieSceneSection* Section : Track->GetAllSections())
			{
				const float Start = Section->HasStartFrame() ? FrameToSeconds(Section->GetInclusiveStartFrame()) : 0.0f;
				const float End = Section->HasEndFrame() ? FrameToSeconds(Section->GetExclusiveEndFrame()) : Length;
				const ImVec2 Min{ TimeToX(Start, TimelineX) + 1.0f, Y + EditorStyle::Scale(3.0f) };
				const ImVec2 Max{ TimeToX(End, TimelineX) - 1.0f, Y + RowHeight() - EditorStyle::Scale(3.0f) };
				const ImU32 Fill = (SectionIndex++ % 2) ? IM_COL32(107, 79, 47, 200) : IM_COL32(47, 93, 107, 200);
				Draw->AddRectFilled(Min, Max, Section->IsActive() ? Fill : IM_COL32(60, 60, 60, 200), EditorStyle::Scale(2.0f));
				if (const UMovieSceneCameraCutSection* Cut = Cast<UMovieSceneCameraCutSection>(Section))
				{
					const FMovieScenePossessable* Camera = MovieScene->FindPossessable(Cut->GetCameraBindingID().GetGuid());
					Draw->AddText({ Min.x + EditorStyle::Scale(4.0f), Y + (RowHeight() - ImGui::GetFontSize()) * 0.5f }, IM_COL32(235, 235, 235, 255), Camera ? Camera->Name.c_str() : "(no camera)");
				}
				if (const UMovieSceneSkeletalAnimationSection* AnimSec = Cast<UMovieSceneSkeletalAnimationSection>(Section))
				{
					const FString AnimName = GetAnimDisplayName(AnimSec->AnimationPath);
					Draw->AddText({ Min.x + EditorStyle::Scale(4.0f), Y + (RowHeight() - ImGui::GetFontSize()) * 0.5f }, IM_COL32(235, 235, 235, 255), AnimName.c_str());
				}
				if (const UMovieSceneEventTriggerSection* Events = Cast<UMovieSceneEventTriggerSection>(Section))
				{
					for (const FFrameNumber& Time : Events->EventChannel.Times)
					{
						const float X = TimeToX(FrameToSeconds(Time), TimelineX);
						Draw->AddRectFilled({ X - EditorStyle::Scale(2.0f), Y + EditorStyle::Scale(4.0f) }, { X + EditorStyle::Scale(2.0f), Y + RowHeight() - EditorStyle::Scale(4.0f) }, IM_COL32(226, 194, 125, 255));
					}
				}
			}

			// 하위 채널 키를 트랙 줄에 통합 다이아몬드로 표시해 접힌 상태에서도 선택 이동 삭제 가능하게 한다
			if (KeySection && KeySection->GetNumChannels() > 0)
			{
				TArray<FFrameNumber> SummaryFrames;
				CollectSectionKeyFrames(KeySection, SummaryFrames);
				bool bDeleteSummaryKey = false;
				FFrameNumber DeleteSummaryFrame;
				const int32 NumSummary = SummaryFrames.Num();
				for (int32 KeyIndex = 0; KeyIndex < NumSummary; ++KeyIndex)
				{
					const FFrameNumber KeyFrame = SummaryFrames[KeyIndex];
					const float X = TimeToX(FrameToSeconds(KeyFrame), TimelineX);
					if (X < TimelineX - KeyRadius() || X > EndX + KeyRadius()) continue;
					const ImVec2 Center{ X, Y + RowHeight() * 0.5f };

					ImGui::PushID(KeyIndex);
					ImGui::SetCursorScreenPos({ X - KeyRadius(), Center.y - KeyRadius() });
					ImGui::InvisibleButton("##TrackKey", { KeyRadius() * 2.0f, KeyRadius() * 2.0f });
					if (ImGui::IsItemHovered() || ImGui::IsItemActive())
						bAnyKeyItemInteracted = true;
					if (ImGui::IsItemActivated())
					{
						if (IO.KeyCtrl)
						{
							ToggleTrackSummaryInSelection(Track, KeySection, KeyFrame);
							SelectedTrack = Track;
							SelectedBinding = Row.Binding;
							SelectedChannel = -1;
							SelectedKey = -1;
							bHasSelectedTrackKey = false;
						}
						else if (SelectedKeys.Num() > 1 && IsTrackSummaryFrameSelected(Track, KeySection, KeyFrame))
						{
							BeginGroupDrag(IO.MousePos.x, TimelineX, Length);
						}
						else
						{
							SelectedKeys.Empty();
							SelectedTrack = Track;
							SelectedBinding = Row.Binding;
							SelectedChannel = -1;
							SelectedKey = -1;
							bHasSelectedTrackKey = true;
							SelectedTrackKeyFrame = KeyFrame;
						}
					}
					if (!bGroupDragging && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
					{
						const int32 MinFrame = KeyIndex > 0 ? SummaryFrames[KeyIndex - 1].Value + 1 : SecondsToFrame(0.0f).Value;
						const int32 MaxFrame = KeyIndex + 1 < NumSummary ? SummaryFrames[KeyIndex + 1].Value - 1 : SecondsToFrame(Length).Value;
						const FFrameNumber TargetFrame = SecondsToFrame(SnapSeconds(XToTime(IO.MousePos.x, TimelineX)));
						SelectedTrackKeyFrame = MoveSectionKeysAtFrame(KeySection, KeyFrame, TargetFrame, MinFrame, MaxFrame);
						Player->Refresh();
						bSyncViewportFromCamera = true;
					}
					if (ImGui::BeginPopupContextItem("##TrackKeyMenu"))
					{
						if (SelectedKeys.Num() > 1 && IsTrackSummaryFrameSelected(Track, KeySection, KeyFrame))
						{
							if (ImGui::MenuItem("Delete Selected Keys"))
								DeleteSelectedKeysGroup();
						}
						else if (ImGui::MenuItem("Delete Keyframe"))
						{
							bDeleteSummaryKey = true;
							DeleteSummaryFrame = KeyFrame;
						}
						ImGui::EndPopup();
					}
					const bool bKeySelected = (SelectedTrack == Track && SelectedChannel == -1 && bHasSelectedTrackKey && SelectedTrackKeyFrame == KeyFrame)
						|| IsTrackSummaryFrameSelected(Track, KeySection, KeyFrame);
					DrawDiamond(Draw, Center, KeyRadius(), bKeySelected ? ColorKeySelected : ColorKey);
					ImGui::PopID();
				}
				if (bDeleteSummaryKey && RemoveSectionKeysAtFrame(KeySection, DeleteSummaryFrame))
				{
					if (bHasSelectedTrackKey && SelectedTrackKeyFrame == DeleteSummaryFrame)
						bHasSelectedTrackKey = false;
					SelectedKey = -1;
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
			}
		}
		else if (KeySection)
		{
			FMovieSceneFloatChannel* Channel = KeySection->GetChannel(Row.Channel);
			const int32 NumKeys = Channel ? Channel->GetNumKeys() : 0;
			for (int32 KeyIndex = 0; KeyIndex < NumKeys; ++KeyIndex)
			{
				const float KeySeconds = FrameToSeconds(Channel->GetTimes()[KeyIndex]);
				const float X = TimeToX(KeySeconds, TimelineX);
				if (X < TimelineX - KeyRadius() || X > EndX + KeyRadius()) continue;
				const ImVec2 Center{ X, Y + RowHeight() * 0.5f };

				ImGui::PushID(KeyIndex);
				ImGui::SetCursorScreenPos({ X - KeyRadius(), Center.y - KeyRadius() });
				ImGui::InvisibleButton("##Key", { KeyRadius() * 2.0f, KeyRadius() * 2.0f });
				if (ImGui::IsItemHovered() || ImGui::IsItemActive())
					bAnyKeyItemInteracted = true;
				const FFrameNumber ChannelKeyFrame = Channel->GetTimes()[KeyIndex];
				if (ImGui::IsItemActivated())
				{
					if (IO.KeyCtrl)
					{
						ToggleKeyInSelection(Track, Row.Channel, ChannelKeyFrame);
						SelectedTrack = Track;
						SelectedBinding = Row.Binding;
						SelectedChannel = Row.Channel;
						SelectedKey = KeyIndex;
						bHasSelectedTrackKey = false;
					}
					else if (SelectedKeys.Num() > 1 && IsKeyInSelection(Track, Row.Channel, ChannelKeyFrame))
					{
						BeginGroupDrag(IO.MousePos.x, TimelineX, Length);
					}
					else
					{
						SelectedKeys.Empty();
						SelectedTrack = Track;
						SelectedBinding = Row.Binding;
						SelectedChannel = Row.Channel;
						SelectedKey = KeyIndex;
						bHasSelectedTrackKey = false;
					}
				}
				if (!bGroupDragging && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
				{
					// 이웃 키를 넘지 못하게 막아 정렬과 인덱스를 유지한다
					const TArray<FFrameNumber>& Times = Channel->GetTimes();
					const int32 MinFrame = KeyIndex > 0 ? Times[KeyIndex - 1].Value + 1 : SecondsToFrame(0.0f).Value;
					const int32 MaxFrame = KeyIndex + 1 < NumKeys ? Times[KeyIndex + 1].Value - 1 : SecondsToFrame(Length).Value;
					const int32 NewFrame = std::clamp(SecondsToFrame(SnapSeconds(XToTime(IO.MousePos.x, TimelineX))).Value, MinFrame, std::max(MinFrame, MaxFrame));
					SelectedKey = Channel->SetKeyTime(KeyIndex, FFrameNumber(NewFrame));
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
				const bool bKeySelected = (bRowSelected && SelectedKey == KeyIndex) || IsKeyInSelection(Track, Row.Channel, ChannelKeyFrame);
				DrawDiamond(Draw, Center, KeyRadius(), bKeySelected ? ColorKeySelected : ColorKey);
				ImGui::PopID();
			}

			// 빈 곳 더블클릭: 현재 평가 값으로 키 추가
			const bool bInRow = IO.MousePos.x >= TimelineX && IO.MousePos.x < EndX && IO.MousePos.y >= Y && IO.MousePos.y < Y + RowHeight();
			if (Channel && bInRow && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
			{
				const FFrameNumber Frame = SecondsToFrame(SnapSeconds(std::clamp(XToTime(IO.MousePos.x, TimelineX), 0.0f, Length)));
				float Value = 0.0f;
				Channel->Evaluate(FFrameTime(Frame), Value);
				SelectedTrack = Track;
				SelectedBinding = Row.Binding;
				SelectedChannel = Row.Channel;
				SelectedKey = Channel->UpdateOrAddKey(Frame, Value);
				bHasSelectedTrackKey = false;
				Player->Refresh();
				bSyncViewportFromCamera = true;
			}
		}

		Draw->PopClipRect();
		ImGui::PopID();
	}

	// 다중 선택 그룹 드래그 갱신 및 종료
	if (bGroupDragging)
	{
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			if (ImGui::IsMouseDragging(ImGuiMouseButton_Left))
				UpdateGroupDrag(IO.MousePos.x, TimelineX);
		}
		else
		{
			bGroupDragging = false;
			GroupDragEntries.Empty();
		}
	}

	// 타임라인 빈 영역 좌클릭 드래그로 키프레임 박스 다중 선택
	const bool bInTimelineBody = IO.MousePos.x >= TimelineX && IO.MousePos.x < EndX && IO.MousePos.y >= RowsTop;
	if (!bGroupDragging && !bMarqueeSelecting && bInTimelineBody && ImGui::IsWindowHovered() &&
		!bAnyKeyItemInteracted && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive() &&
		ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		bMarqueeSelecting = true;
		bMarqueeAdditive = IO.KeyCtrl || IO.KeyShift;
		MarqueeStart = IO.MousePos;
		MarqueeEnd = IO.MousePos;
		MarqueeBaseSelection = SelectedKeys;
	}
	if (bMarqueeSelecting)
	{
		MarqueeEnd = IO.MousePos;
		const float DragDX = MarqueeEnd.x - MarqueeStart.x;
		const float DragDY = MarqueeEnd.y - MarqueeStart.y;
		const bool bDraggedEnough = (DragDX * DragDX + DragDY * DragDY) > 9.0f;
		const float MinX = std::clamp(std::min(MarqueeStart.x, MarqueeEnd.x), TimelineX, EndX);
		const float MaxX = std::clamp(std::max(MarqueeStart.x, MarqueeEnd.x), TimelineX, EndX);
		const float MinY = std::min(MarqueeStart.y, MarqueeEnd.y);
		const float MaxY = std::max(MarqueeStart.y, MarqueeEnd.y);
		if (bDraggedEnough)
		{
			SelectKeysInMarquee(Rows, RowsTop, TimelineX, MinX, MaxX, MinY, MaxY, bMarqueeAdditive);
			SelectedKey = -1;
			bHasSelectedTrackKey = false;
			Draw->AddRectFilled({ MinX, MinY }, { MaxX, MaxY }, EditorColor::WithAlpha(EditorColor::Accent, 45));
			Draw->AddRect({ MinX, MinY }, { MaxX, MaxY }, EditorColor::AccentBright, 0.0f, 0, EditorStyle::Scale(1.0f));
		}
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			if (!bDraggedEnough && !bMarqueeAdditive)
			{
				SelectedKeys.Empty();
				SelectedKey = -1;
				bHasSelectedTrackKey = false;
			}
			bMarqueeSelecting = false;
			MarqueeBaseSelection.Empty();
		}
	}

	const float Bottom = RowsTop + Rows.Num() * RowHeight();
	const float LengthX = TimeToX(Length, TimelineX);
	if (LengthX < EndX) Draw->AddRectFilled({ std::max(LengthX, TimelineX), RowsTop }, { EndX, std::max(Bottom, RowsTop + EditorStyle::Scale(40.0f)) }, IM_COL32(0, 0, 0, 90));
	const float PlayX = TimeToX(GetPlayheadSeconds(), TimelineX);
	if (PlayX >= TimelineX && PlayX <= EndX)
		Draw->AddLine({ PlayX, Origin.y }, { PlayX, std::max(Bottom, RowsTop + EditorStyle::Scale(40.0f)) }, ColorPlayhead, EditorStyle::Scale(2.0f));

	// 선택한 키 Delete
	if (ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete))
	{
		if (!SelectedKeys.IsEmpty())
		{
			DeleteSelectedKeysGroup();
		}
		else if (SelectedKey >= 0)
		{
			if (UMovieSceneSection* Section = GetKeySection(SelectedTrack))
				if (FMovieSceneFloatChannel* Channel = Section->GetChannel(SelectedChannel))
				{
					Channel->RemoveKey(SelectedKey);
					SelectedKey = -1;
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
		}
		else if (bHasSelectedTrackKey && SelectedChannel == -1)
		{
			if (UMovieSceneSection* Section = GetKeySection(SelectedTrack))
			{
				if (RemoveSectionKeysAtFrame(Section, SelectedTrackKeyFrame))
				{
					bHasSelectedTrackKey = false;
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
			}
		}
	}

	if (PendingTrackClass)
	{
		UMovieSceneTrack* Track = MovieScene->AddTrack(PendingTrackClass, PendingTrackBinding);
		if (UMovieScenePropertyTrack* Property = Cast<UMovieScenePropertyTrack>(Track))
			Property->SetPropertyNameAndPath(PropertyNameBuffer);
	}
	if (PendingDeleteTrack)
	{
		if (bPilotCameraCut && PendingDeleteTrack == MovieScene->GetCameraCutTrack())
			StopPiloting(true);
		Player->Stop();
		bSyncViewportFromCamera = true;
		MovieScene->RemoveTrack(PendingDeleteTrack);
		ClearSelection();
	}
	if (PendingDeleteBinding.IsValid())
	{
		if (PilotedBinding.IsValid() && PilotedBinding == PendingDeleteBinding)
			StopPiloting(true);
		Player->Stop();
		bSyncViewportFromCamera = true;
		MovieScene->RemovePossessable(PendingDeleteBinding);
		Sequence->UnbindPossessableObjects(PendingDeleteBinding);
		ClearSelection();
	}

	ImGui::SetCursorScreenPos({ Origin.x, std::max(Bottom, RowsTop + EditorStyle::Scale(40.0f)) });
	ImGui::Dummy({ 1.0f, EditorStyle::Scale(4.0f) });
}

void FSequencerPanel::DrawDetails()
{
	UMovieScene* MovieScene = GetMovieScene();
	if (!MovieScene) return;

	if (SelectedKeys.Num() > 1)
	{
		ImGui::Text("Selected Keys: %d", SelectedKeys.Num());
		ImGui::SetNextItemWidth(EditorStyle::Scale(110.0f));
		ImGui::DragFloat("Shift (s)", &GroupShiftSeconds, 0.05f, -GetLengthSeconds(), GetLengthSeconds(), "%.2f s");
		ImGui::SameLine();
		if (ImGui::Button("Apply Shift"))
		{
			const int32 DeltaFrames = SecondsToFrame(GroupShiftSeconds).Value - SecondsToFrame(0.0f).Value;
			ShiftSelectedKeysByDelta(DeltaFrames, GetLengthSeconds());
			GroupShiftSeconds = 0.0f;
		}
		ImGui::SameLine();
		if (ImGui::Button("Delete Selected Keys"))
		{
			DeleteSelectedKeysGroup();
		}
		ImGui::TextDisabled("Drag any highlighted keyframe horizontally to move the whole group together, or press Delete.");
		return;
	}

	if (!SelectedTrack)
	{
		ImGui::TextDisabled("+ Actor binds a level actor. + Camera spawns and pilots a camera. Click Pilot on any camera row to control it from the viewport.");
		ImGui::TextDisabled("Drag on empty timeline space to box-select multiple keyframes and move them together. Press K (or Auto Key) while piloting.");
		return;
	}
	if (SelectedTrack == MovieScene->GetCameraCutTrack())
	{
		DrawCameraCutDetails();
		return;
	}
	if (Cast<UMovieSceneSkeletalAnimationTrack>(SelectedTrack))
	{
		DrawAnimationDetails();
		return;
	}

	UMovieSceneSection* Section = GetKeySection(SelectedTrack);
	if (!Section) return;
	if (Cast<UMovieSceneEventTriggerSection>(Section))
	{
		DrawEventDetails(*Section);
		return;
	}

	FMovieSceneFloatChannel* Channel = SelectedChannel >= 0 ? Section->GetChannel(SelectedChannel) : nullptr;
	if (!Channel)
	{
		DrawSectionDetails(*Section);
		return;
	}
	DrawChannelDetails(*Section, *Channel);
	ImGui::SameLine();
	DrawCurvePreview(*Channel);
}

void FSequencerPanel::DrawSectionDetails(UMovieSceneSection& Section)
{
	const char* CompletionNames[] = { "Keep State", "Restore State", "Project Default" };
	int32 Completion = static_cast<int32>(Section.EvalOptions.CompletionMode);
	ImGui::SetNextItemWidth(EditorStyle::Scale(160.0f));
	if (ImGui::Combo("When Finished", &Completion, CompletionNames, IM_ARRAYSIZE(CompletionNames)))
		Section.EvalOptions.CompletionMode = static_cast<EMovieSceneCompletionMode>(Completion);
	bool bActive = Section.IsActive();
	if (ImGui::Checkbox("Active", &bActive)) { Section.SetIsActive(bActive); Player->Refresh(); }

	if (UMovieSceneFadeSection* Fade = Cast<UMovieSceneFadeSection>(&Section))
	{
		if (ImGui::ColorEdit3("Fade Color", Fade->FadeColor.RGBA)) Player->Refresh();
	}
	if (UMovieSceneCameraOverlaySection* Overlay = Cast<UMovieSceneCameraOverlaySection>(&Section))
	{
		ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
		if (ImGui::DragFloat("Letterbox Aspect", &Overlay->LetterboxAspect, 0.01f, 1.0f, 4.0f, "%.2f")) Player->Refresh();
	}
	if (UMovieScenePropertyTrack* Property = Cast<UMovieScenePropertyTrack>(SelectedTrack))
		ImGui::Text("Property: %s", Property->GetPropertyBinding().PropertyName.c_str());

	if (Section.GetNumChannels() > 0)
	{
		if (bHasSelectedTrackKey)
		{
			float KeySeconds = FrameToSeconds(SelectedTrackKeyFrame);
			ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
			if (ImGui::DragFloat("Selected Key Time", &KeySeconds, 0.01f, 0.0f, GetLengthSeconds(), "%.3f s"))
			{
				const int32 MinFrame = SecondsToFrame(0.0f).Value;
				const int32 MaxFrame = SecondsToFrame(GetLengthSeconds()).Value;
				SelectedTrackKeyFrame = MoveSectionKeysAtFrame(&Section, SelectedTrackKeyFrame, SecondsToFrame(SnapSeconds(KeySeconds)), MinFrame, MaxFrame);
				Player->Refresh();
				bSyncViewportFromCamera = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("Delete Keyframe"))
			{
				if (RemoveSectionKeysAtFrame(&Section, SelectedTrackKeyFrame))
				{
					bHasSelectedTrackKey = false;
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
			}
		}

		TArray<FFrameNumber> SummaryFrames;
		CollectSectionKeyFrames(&Section, SummaryFrames);
		if (!SummaryFrames.IsEmpty())
		{
			if (ImGui::Button("Delete Keys at Playhead"))
			{
				if (RemoveSectionKeysAtFrame(&Section, SecondsToFrame(SnapSeconds(GetPlayheadSeconds()))))
				{
					bHasSelectedTrackKey = false;
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
			}
			ImGui::SameLine();
			if (ImGui::Button("Clear All Keys"))
			{
				if (ClearSectionKeys(&Section))
				{
					bHasSelectedTrackKey = false;
					Player->Refresh();
					bSyncViewportFromCamera = true;
				}
			}
		}
	}
	ImGui::TextDisabled("Click a track keyframe to move or delete all channels together, or expand to edit a single channel");
}

void FSequencerPanel::DrawChannelDetails(UMovieSceneSection& Section, FMovieSceneFloatChannel& Channel)
{
	ImGui::BeginGroup();
	if (SelectedKey < 0 || SelectedKey >= Channel.GetNumKeys())
	{
		ImGui::TextDisabled("No key selected");
		ImGui::EndGroup();
		return;
	}

	const double TickRate = GetMovieScene()->GetTickResolution().AsDecimal();
	FMovieSceneFloatValue& Key = Channel.GetValues()[SelectedKey];
	bool bChanged = false;

	float Seconds = FrameToSeconds(Channel.GetTimes()[SelectedKey]);
	ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
	if (ImGui::DragFloat("Time", &Seconds, 0.01f, 0.0f, GetLengthSeconds(), "%.3f s"))
	{
		SelectedKey = Channel.SetKeyTime(SelectedKey, SecondsToFrame(Seconds));
		Player->Refresh();
		bSyncViewportFromCamera = true;
		ImGui::EndGroup();
		return;
	}
	ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
	bChanged |= ImGui::DragFloat("Value", &Key.Value, 0.05f);

	const char* InterpNames[] = { "Linear", "Constant", "Cubic" };
	int32 Interp = static_cast<int32>(Key.InterpMode);
	ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
	if (ImGui::Combo("Interp", &Interp, InterpNames, IM_ARRAYSIZE(InterpNames)))
	{
		Key.InterpMode = static_cast<ERichCurveInterpMode>(Interp);
		bChanged = true;
	}
	const char* TangentNames[] = { "Auto", "User", "Break" };
	int32 TangentMode = static_cast<int32>(Key.TangentMode);
	ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
	if (ImGui::Combo("Tangent", &TangentMode, TangentNames, IM_ARRAYSIZE(TangentNames)))
	{
		Key.TangentMode = static_cast<ERichCurveTangentMode>(TangentMode);
		bChanged = true;
	}

	// 저장은 값/틱(UE와 같음). 편집은 값/초
	ImGui::BeginDisabled(Key.TangentMode == RCTM_Auto);
	float Arrive = static_cast<float>(Key.Tangent.ArriveTangent * TickRate);
	float Leave = static_cast<float>(Key.Tangent.LeaveTangent * TickRate);
	ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
	if (ImGui::DragFloat("Arrive /s", &Arrive, 0.05f))
	{
		Key.Tangent.ArriveTangent = static_cast<float>(Arrive / TickRate);
		if (Key.TangentMode == RCTM_User) Key.Tangent.LeaveTangent = Key.Tangent.ArriveTangent;
		bChanged = true;
	}
	ImGui::SetNextItemWidth(EditorStyle::Scale(120.0f));
	if (ImGui::DragFloat("Leave /s", &Leave, 0.05f))
	{
		Key.Tangent.LeaveTangent = static_cast<float>(Leave / TickRate);
		if (Key.TangentMode == RCTM_User) Key.Tangent.ArriveTangent = Key.Tangent.LeaveTangent;
		bChanged = true;
	}
	ImGui::EndDisabled();

	const bool bDelete = ImGui::Button("Delete Key");
	ImGui::EndGroup();

	if (bDelete)
	{
		Channel.RemoveKey(SelectedKey);
		SelectedKey = -1;
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
	else if (bChanged)
	{
		Channel.AutoSetTangents();
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
}

void FSequencerPanel::DrawCurvePreview(const FMovieSceneFloatChannel& Channel)
{
	const ImVec2 Size{ std::max(ImGui::GetContentRegionAvail().x, EditorStyle::Scale(100.0f)), EditorStyle::Scale(160.0f) };
	const ImVec2 P = ImGui::GetCursorScreenPos();
	ImDrawList* Draw = ImGui::GetWindowDrawList();
	Draw->AddRectFilled(P, { P.x + Size.x, P.y + Size.y }, IM_COL32(22, 24, 26, 255));
	ImGui::Dummy(Size);
	const float Length = GetLengthSeconds();
	if (Channel.GetNumKeys() == 0 || Length <= 0.0f) return;

	constexpr int32 Samples = 160;
	float Values[Samples + 1];
	float MinValue = Channel.GetValues()[0].Value;
	float MaxValue = MinValue;
	for (int32 Index = 0; Index <= Samples; ++Index)
	{
		Values[Index] = 0.0f;
		Channel.Evaluate(FFrameTime(SecondsToFrame(Length * Index / Samples)), Values[Index]);
		MinValue = std::min(MinValue, Values[Index]);
		MaxValue = std::max(MaxValue, Values[Index]);
	}
	const float Range = std::max(MaxValue - MinValue, 1e-3f);
	std::function<ImVec2(float, float)> ToScreen = [&](float Seconds, float Value) -> ImVec2
	{
		return ImVec2{ P.x + Size.x * Seconds / Length, P.y + Size.y - EditorStyle::Scale(8.0f) - (Size.y - EditorStyle::Scale(16.0f)) * (Value - MinValue) / Range };
	};
	for (int32 Index = 0; Index < Samples; ++Index)
		Draw->AddLine(ToScreen(Length * Index / Samples, Values[Index]), ToScreen(Length * (Index + 1) / Samples, Values[Index + 1]),
			IM_COL32(120, 200, 230, 255), EditorStyle::Scale(1.5f));
	for (int32 Index = 0; Index < Channel.GetNumKeys(); ++Index)
		DrawDiamond(Draw, ToScreen(FrameToSeconds(Channel.GetTimes()[Index]), Channel.GetValues()[Index].Value), EditorStyle::Scale(4.0f),
			Index == SelectedKey ? ColorKeySelected : ColorKey);
	char RangeText[48];
	std::snprintf(RangeText, sizeof(RangeText), "%.2f .. %.2f", MinValue, MaxValue);
	Draw->AddText({ P.x + 4.0f, P.y + 2.0f }, IM_COL32(150, 150, 150, 255), RangeText);
	const float PlayX = P.x + Size.x * GetPlayheadSeconds() / Length;
	Draw->AddLine({ PlayX, P.y }, { PlayX, P.y + Size.y }, ColorPlayhead);
}

void FSequencerPanel::DrawCameraCutDetails()
{
	UMovieScene* MovieScene = GetMovieScene();
	UMovieSceneCameraCutTrack* Track = Cast<UMovieSceneCameraCutTrack>(MovieScene->GetCameraCutTrack());
	if (!Track) return;

	ImGui::SetNextItemWidth(EditorStyle::Scale(180.0f));
	BindingCombo("Camera", MovieScene, NewCutCamera);
	ImGui::SameLine();
	ImGui::BeginDisabled(!NewCutCamera.IsValid());
	if (ImGui::Button("Add Cut at Playhead"))
	{
		Track->AddNewCameraCut(FMovieSceneObjectBindingID(NewCutCamera), SecondsToFrame(SnapSeconds(GetPlayheadSeconds())));
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::Checkbox("Can Blend", &Track->bCanBlend);

	UMovieSceneSection* RemoveSection = nullptr;
	int32 Index = 0;
	for (UMovieSceneSection* Section : Track->GetAllSections())
	{
		UMovieSceneCameraCutSection* Cut = static_cast<UMovieSceneCameraCutSection*>(Section);
		ImGui::PushID(Index++);
		float Start = FrameToSeconds(Cut->GetInclusiveStartFrame());
		ImGui::SetNextItemWidth(EditorStyle::Scale(90.0f));
		ImGui::DragFloat("##Start", &Start, 0.01f, 0.0f, GetLengthSeconds(), "%.2f s");
		if (ImGui::IsItemEdited()) Cut->SetStartFrame(SecondsToFrame(Start));
		if (ImGui::IsItemDeactivatedAfterEdit()) { Track->RearrangeAllSections(); Player->Refresh(); bSyncViewportFromCamera = true; }
		ImGui::SameLine();
		FGuid Camera = Cut->GetCameraBindingID().GetGuid();
		ImGui::SetNextItemWidth(EditorStyle::Scale(180.0f));
		if (BindingCombo("##Camera", MovieScene, Camera))
		{
			Cut->SetCameraBindingID(FMovieSceneObjectBindingID(Camera));
			Player->Refresh();
			bSyncViewportFromCamera = true;
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("X")) RemoveSection = Section;
		ImGui::PopID();
	}
	if (RemoveSection)
	{
		Track->RemoveSection(RemoveSection);
		Track->RearrangeAllSections();
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
}

void FSequencerPanel::DrawAnimationDetails()
{
	UMovieScene* MovieScene = GetMovieScene();
	UMovieSceneSkeletalAnimationTrack* Track = Cast<UMovieSceneSkeletalAnimationTrack>(SelectedTrack);
	if (!MovieScene || !Track) return;

	UObject* BoundObject = SelectedBinding.IsValid() ? ResolveBinding(SelectedBinding) : nullptr;
	USkeletalMeshComponent* SkelComp = MovieSceneHelpers::SkeletalMeshComponentFromRuntimeObject(BoundObject);

	ImGui::SetNextItemWidth(EditorStyle::Scale(240.0f));
	AnimSequenceCombo("Animation", SkelComp, NewAnimationPath);
	ImGui::SameLine();
	ImGui::BeginDisabled(NewAnimationPath.empty());
	if (ImGui::Button("Add Anim at Playhead"))
	{
		Track->AddNewAnimation(NewAnimationPath, SecondsToFrame(SnapSeconds(GetPlayheadSeconds())), MovieScene->GetTickResolution());
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
	ImGui::EndDisabled();

	UMovieSceneSection* RemoveSection = nullptr;
	const float Length = GetLengthSeconds();
	int32 Index = 0;
	for (UMovieSceneSection* Section : Track->GetAllSections())
	{
		UMovieSceneSkeletalAnimationSection* AnimSec = Cast<UMovieSceneSkeletalAnimationSection>(Section);
		if (!AnimSec) continue;
		ImGui::PushID(Index++);
		bool bChanged = false;

		float Start = AnimSec->HasStartFrame() ? FrameToSeconds(AnimSec->GetInclusiveStartFrame()) : 0.0f;
		float End = AnimSec->HasEndFrame() ? FrameToSeconds(AnimSec->GetExclusiveEndFrame()) : Length;
		ImGui::SetNextItemWidth(EditorStyle::Scale(75.0f));
		if (ImGui::DragFloat("##Start", &Start, 0.01f, 0.0f, Length, "%.2f s"))
		{
			Start = SnapSeconds(Start);
			AnimSec->SetStartFrame(SecondsToFrame(Start));
			if (AnimSec->HasEndFrame() && End <= Start)
				AnimSec->SetEndFrame(SecondsToFrame(Start) + FFrameNumber(1));
			bChanged = true;
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(EditorStyle::Scale(75.0f));
		if (ImGui::DragFloat("##End", &End, 0.01f, Start, Length, "%.2f s"))
		{
			End = SnapSeconds(std::max(End, Start + 0.01f));
			AnimSec->SetEndFrame(SecondsToFrame(End));
			bChanged = true;
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(EditorStyle::Scale(170.0f));
		if (AnimSequenceCombo("##Anim", SkelComp, AnimSec->AnimationPath))
			bChanged = true;
		ImGui::SameLine();
		ImGui::SetNextItemWidth(EditorStyle::Scale(55.0f));
		if (ImGui::DragFloat("Rate", &AnimSec->PlayRate, 0.05f, 0.05f, 5.0f, "%.2f"))
			bChanged = true;
		ImGui::SameLine();
		ImGui::SetNextItemWidth(EditorStyle::Scale(60.0f));
		if (ImGui::DragFloat("Off", &AnimSec->StartOffset, 0.01f, 0.0f, 60.0f, "%.2f s"))
			bChanged = true;
		ImGui::SameLine();
		if (ImGui::Checkbox("Loop", &AnimSec->bLoop))
			bChanged = true;
		ImGui::SameLine();
		if (ImGui::Checkbox("Rev", &AnimSec->bReverse))
			bChanged = true;
		ImGui::SameLine();
		if (ImGui::SmallButton("Fit"))
		{
			const float ClipLength = AnimSec->GetClipLengthSeconds();
			if (ClipLength > 0.0f)
			{
				const float SafeRate = std::max(AnimSec->PlayRate, 0.05f);
				AnimSec->SetEndFrame(AnimSec->GetInclusiveStartFrame() + MovieScene->GetTickResolution().AsFrameNumber(ClipLength / SafeRate));
				bChanged = true;
			}
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("X")) RemoveSection = Section;

		if (bChanged)
		{
			Player->Refresh();
			bSyncViewportFromCamera = true;
		}
		ImGui::PopID();
	}
	if (RemoveSection)
	{
		Track->RemoveSection(RemoveSection);
		Player->Refresh();
		bSyncViewportFromCamera = true;
	}
}

void FSequencerPanel::DrawEventDetails(UMovieSceneSection& Section)
{
	UMovieSceneEventTriggerSection& Events = static_cast<UMovieSceneEventTriggerSection&>(Section);
	const char* KindNames[] = { "HitStop", "Log" };
	int32 Kind = static_cast<int32>(NewEvent.Kind);
	ImGui::SetNextItemWidth(EditorStyle::Scale(100.0f));
	if (ImGui::Combo("Kind", &Kind, KindNames, IM_ARRAYSIZE(KindNames))) NewEvent.Kind = static_cast<EMovieSceneEventKind>(Kind);
	ImGui::SameLine();
	if (NewEvent.Kind == EMovieSceneEventKind::HitStop)
	{
		ImGui::SetNextItemWidth(EditorStyle::Scale(80.0f));
		ImGui::DragFloat("Duration", &NewEvent.Duration, 0.01f, 0.01f, 2.0f, "%.2f");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(EditorStyle::Scale(80.0f));
		ImGui::DragFloat("Dilation", &NewEvent.Dilation, 0.01f, 0.0001f, 1.0f, "%.3f");
	}
	else
	{
		char Buffer[128];
		std::snprintf(Buffer, sizeof(Buffer), "%s", NewEvent.Message.c_str());
		ImGui::SetNextItemWidth(EditorStyle::Scale(200.0f));
		if (ImGui::InputText("Message", Buffer, sizeof(Buffer))) NewEvent.Message = Buffer;
	}
	ImGui::SameLine();
	if (ImGui::Button("Add at Playhead"))
		Events.EventChannel.AddKey(SecondsToFrame(SnapSeconds(GetPlayheadSeconds())), NewEvent);

	int32 RemoveIndex = -1;
	for (int32 Index = 0; Index < Events.EventChannel.GetNumKeys(); ++Index)
	{
		const FMovieSceneEvent& Event = Events.EventChannel.Events[Index];
		ImGui::PushID(Index);
		float Seconds = FrameToSeconds(Events.EventChannel.Times[Index]);
		ImGui::SetNextItemWidth(EditorStyle::Scale(90.0f));
		ImGui::DragFloat("##Time", &Seconds, 0.01f, 0.0f, GetLengthSeconds(), "%.2f s");
		if (ImGui::IsItemDeactivatedAfterEdit()) Events.EventChannel.SetKeyTime(Index, SecondsToFrame(SnapSeconds(Seconds)));
		ImGui::SameLine();
		if (Event.Kind == EMovieSceneEventKind::HitStop) ImGui::Text("HitStop %.2fs x%.3f", Event.Duration, Event.Dilation);
		else ImGui::Text("Log \"%s\"", Event.Message.c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("X")) RemoveIndex = Index;
		ImGui::PopID();
	}
	if (RemoveIndex >= 0) Events.EventChannel.RemoveKey(RemoveIndex);
}
