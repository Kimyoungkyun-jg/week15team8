#include "EnginePCH.h"

#include "Launch/EntryPoint.h"
#include "Core/Misc/Paths.h"
#include "Engine/GameEngine.h"

UClass* GetEngineClass()
{
	return UGameEngine::StaticClass();
}
// 패키지된 게임은 exe 옆의 .kproject를 쓴다. 개발 중에는 설정이 있는 단일 프로젝트를 찾는다.
std::filesystem::path ResolveProjectFile(HINSTANCE hInstance, const std::filesystem::path& FromCommandLine)
{
	(void)hInstance;
	if (!FromCommandLine.empty()) return FromCommandLine;

	wchar_t ExePath[MAX_PATH] = {};
	if (GetModuleFileNameW(nullptr, ExePath, MAX_PATH))
	{
		const std::filesystem::path Found = FPaths::FindProjectFileIn(std::filesystem::path(ExePath).parent_path());
		if (!Found.empty()) return Found;
	}

	std::filesystem::path Found = FPaths::FindProjectFileIn(FPaths::EngineDir());
	if (Found.empty())
	{
		std::error_code Error;
		for (const auto& Entry : std::filesystem::directory_iterator(FPaths::EngineDir(), Error))
		{
			if (!Entry.is_directory(Error) ||
				!std::filesystem::is_regular_file(Entry.path() / "Config/DefaultGame.ini", Error)) continue;
			const std::filesystem::path Candidate = FPaths::FindProjectFileIn(Entry.path());
			if (Candidate.empty()) continue;
			if (!Found.empty())
			{
				MessageBoxW(nullptr, L"Multiple game projects found. Pass a .kproject file on the command line.",
					L"Kurisu Engine", MB_OK | MB_ICONERROR);
				return {};
			}
			Found = Candidate;
		}
	}
	if (Found.empty()) Found = FPaths::FindProjectFileIn(FPaths::EngineDir() / "DefaultProject");
	if (Found.empty())
		MessageBoxW(nullptr, L"No .kproject file found. Pass one on the command line: KurisuGame.exe Path/To/Game.kproject",
			L"Kurisu Engine", MB_OK | MB_ICONERROR);
	return Found;
}
