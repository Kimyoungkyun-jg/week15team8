#include "EnginePCH.h"
#include "Editor/LevelEditor/LevelEditorTab.h"
#include "Editor/KurisuEd/EditorFileUtils.h"
#include "Asset/FbxImporter/FbxMeshBake.h"
#include "Editor/EditorUI/EditorPanel.h"
#include "Engine/GameInstance.h"
#include "Engine/GameSettings.h"
#include "Core/Misc/Paths.h"
#include "UObject/UObjectHash.h"
#include <algorithm>
#include <filesystem>

// 레벨 에디터 패널끼리만 도킹되게 하는 윈도우 클래스 ID. 레벨 에디터 탭은 하나뿐이라 고정 이름을 쓴다.
static const ImGuiID PanelClassId = ImHashStr("LevelEditorPanelClass");

FLevelEditorTab::FLevelEditorTab()
{
	OnLevelLoaded.Add([this](std::string_view Path) {
		FLevelEditorTab::UpdateTabName(Path);
	});

	FLevelEditorTab::UpdateTabName(FEditorFileUtils::CurrentScenePath);
}

void FLevelEditorTab::DrawMenuBar()
{
	////////////////////////////////////////////////////////////
	// File 탭
	////////////////////////////////////////////////////////////

	if (ImGui::BeginMenu("File"))
	{
		if (ImGui::MenuItem("New Scene")) { OnNewScene.Broadcast(false); }
		if (ImGui::MenuItem("Empty Scene")) { OnNewScene.Broadcast(true); }
		if (ImGui::MenuItem("Open Scene...")) { OnOpenScene.Broadcast(); }

		ImGui::Separator();

		if (ImGui::MenuItem("Save")) { OnSaveScene.Broadcast(); }
		if (ImGui::MenuItem("Save As...")) { OnSaveSceneAs.Broadcast(); }

		ImGui::Separator();

		if (ImGui::BeginMenu("Import FBX"))
		{
			if (ImGui::MenuItem("Static Mesh...")) { OnImportFbx.Broadcast(EFbxImportMode::Static); }
			if (ImGui::MenuItem("Skeletal Mesh...")) { OnImportFbx.Broadcast(EFbxImportMode::Skeletal); }
			ImGui::EndMenu();
		}

		ImGui::EndMenu();
	}



	////////////////////////////////////////////////////////////
	// Edit 탭
	////////////////////////////////////////////////////////////

	if (ImGui::BeginMenu("Edit"))
	{
		const bool bCanUndo = CanUndoQuery && CanUndoQuery();
		const bool bCanRedo = CanRedoQuery && CanRedoQuery();
		const char* UndoAction = (bCanUndo && GetUndoLabelQuery) ? GetUndoLabelQuery() : "";
		const char* RedoAction = (bCanRedo && GetRedoLabelQuery) ? GetRedoLabelQuery() : "";
		const FString UndoLabel = (UndoAction && UndoAction[0]) ? std::format("Undo {}", UndoAction) : FString("Undo");
		const FString RedoLabel = (RedoAction && RedoAction[0]) ? std::format("Redo {}", RedoAction) : FString("Redo");
		if (ImGui::MenuItem(UndoLabel.c_str(), "Ctrl+Z", false, bCanUndo)) { OnUndo.Broadcast(); }
		if (ImGui::MenuItem(RedoLabel.c_str(), "Ctrl+Y", false, bCanRedo)) { OnRedo.Broadcast(); }
		ImGui::Separator();
		if (ImGui::MenuItem("Project Settings...", nullptr, false, FPaths::HasProject()))
		{
			const FString Path = FPaths::ToUtf8(FPaths::ProjectDir() / L"Config/DefaultGame.ini");
			SelectedGameInstanceClass = FGameSettings::Load(Path).GameInstanceClassName;
			ProjectSettingsError.clear();
			bOpenProjectSettings = true;
		}
		ImGui::EndMenu();
	}



	////////////////////////////////////////////////////////////
	// Window 탭
	////////////////////////////////////////////////////////////

	EditorDock::DrawWindowMenu(Panels);



	////////////////////////////////////////////////////////////
	// Build 탭
	////////////////////////////////////////////////////////////

	if (ImGui::BeginMenu("Build"))
	{
		const bool bCanPackage = !IsPackaging || !IsPackaging();
		if (ImGui::MenuItem("Package Game (Release)", nullptr, false, bCanPackage)) { OnPackageGame.Broadcast(); }

		ImGui::MenuItem("Capture Build Debug", nullptr, &bCaptureNavigationBuildDebug);

		if (ImGui::MenuItem("Build Navigation"))
			OnBuildNavigation.Broadcast(bCaptureNavigationBuildDebug);

		ImGui::EndMenu();
	}
}

void FLevelEditorTab::Tick(float DeltaTime)
{
	for (auto& Panel : Panels)
		Panel->Tick(DeltaTime);
}

void FLevelEditorTab::OnRender(bool bActive)
{
	BottomBar.BeginFrame(bActive);

	if (bActive)
	{
		Toolbar.Draw();
	}

	const ImVec2 TabWinPos = ImGui::GetWindowPos();
	const float StatusBarHeight = FBottomDrawerBar::GetHeight();

	if (bUseDockSpace && (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable))
	{
		// 부모 창이 달라져도 기존 패널 도킹 ID는 유지한다.
		const ImGuiID DockSpaceId = ImHashStr("EngineDockingSpace", 0, ImHashStr("DockingSpace"));
		ImGuiDockNodeFlags Flags = bPassthruCentralNode
			? ImGuiDockNodeFlags_PassthruCentralNode : ImGuiDockNodeFlags_None;
		if (!bActive)
			Flags |= ImGuiDockNodeFlags_KeepAliveOnly;

		const float DockHeight = bActive
			? std::max(1.0f, ImGui::GetContentRegionAvail().y - StatusBarHeight - ImGui::GetStyle().ItemSpacing.y)
			: 0.0f;
		const ImGuiWindowClass DockSpaceClass = EditorDock::MakeDockSpaceClass(PanelClassId);
		ImGui::DockSpace(DockSpaceId, ImVec2(0.0f, DockHeight), Flags, &DockSpaceClass);
	}

	if (bActive)
	{
		DrawProjectSettings();
		// 레벨 에디터 패널은 창을 각자 Begin하므로, 여기서 다음 창의 클래스를 미리 지정한다.
		const ImGuiWindowClass PanelClass = EditorDock::MakePanelClass(PanelClassId);
		for (auto& Panel : Panels)
		{
			if (!Panel->IsOpen())
				continue;

			ImGui::SetNextWindowClass(&PanelClass);
			Panel->OnRender();
			// 패널이 창을 열지 않고 돌아오면 지정한 클래스가 엉뚱한 창에 붙지 않게 지운다.
			GImGui->NextWindowData.HasFlags &= ~ImGuiNextWindowDataFlags_HasWindowClass;
		}

		BottomBar.Draw(TabWinPos);
	}
}

void FLevelEditorTab::DrawProjectSettings()
{
	if (bOpenProjectSettings)
	{
		ImGui::OpenPopup("Project Settings");
		bOpenProjectSettings = false;
	}
	if (!ImGui::IsPopupOpen("Project Settings")) return;
	ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);
	if (!ImGui::BeginPopupModal("Project Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

	ImGui::TextUnformatted("Game Instance Class");
	UClass* BaseClass = UGameInstance::StaticClass();
	UClass* SelectedClass = SelectedGameInstanceClass.empty() ? BaseClass : FindClass(SelectedGameInstanceClass);
	const bool bValidClass = SelectedClass && SelectedClass->IsChildOf(BaseClass) && SelectedClass->Constructor;
	const FString Preview = bValidClass
		? SelectedClass->Name : ("Missing: " + SelectedGameInstanceClass);
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::BeginCombo("##GameInstanceClass", Preview.c_str()))
	{
		TArray<UClass*> Candidates;
		Candidates.Add(BaseClass);
		GetDerivedClasses(BaseClass, Candidates, true);
		std::sort(Candidates.begin(), Candidates.end(), [](const UClass* A, const UClass* B) { return A->Name < B->Name; });
		for (UClass* Candidate : Candidates)
		{
			if (!Candidate || !Candidate->Constructor) continue;
			const bool bSelected = Candidate == SelectedClass;
			if (ImGui::Selectable(Candidate->Name.c_str(), bSelected))
				SelectedGameInstanceClass = Candidate == BaseClass ? FString() : Candidate->Name;
			if (bSelected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	ImGui::TextDisabled("Applies to the next Play or game session.");
	if (!ProjectSettingsError.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", ProjectSettingsError.c_str());
	ImGui::BeginDisabled(!bValidClass);
	if (ImGui::Button("Save"))
	{
		const FString Path = FPaths::ToUtf8(FPaths::ProjectDir() / L"Config/DefaultGame.ini");
		if (FGameSettings::SaveGameInstanceClass(Path, SelectedGameInstanceClass)) ImGui::CloseCurrentPopup();
		else ProjectSettingsError = "Could not save project settings.";
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
}

void FLevelEditorTab::SetDockSpaceOptions(bool bEnabled, bool bPassthru)
{
	bUseDockSpace = bEnabled;
	bPassthruCentralNode = bPassthru;
}

void FLevelEditorTab::UpdateTabName(std::string_view InPath)
{
	const FString LevelName = InPath.empty()
		? "EmptyLevel" : std::filesystem::path(InPath).filename().string();
	TabName = LevelName + " (LevelEditor)###LevelEditor";
}
