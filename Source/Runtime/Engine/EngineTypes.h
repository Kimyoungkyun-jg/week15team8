#pragma once

enum class EWorldType : uint8
{
	None,
	Game,
	Editor,
	PIE,
	EditorPreview,
};

enum class EWorldNetMode : uint8
{
	Standalone,
	ListenServer,
	Client,
};
