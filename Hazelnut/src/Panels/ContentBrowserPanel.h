#pragma once

#include "Hazel/Core/Base.h"

#include <filesystem>
#include <memory>

namespace Hazel
{
	class Texture2D;

	class ContentBrowserPanel
	{
	public:
		enum class ActionType
		{
			None = 0,
			OpenScene,
			CreateScene,
			CreateFolder,
			DeletePath,
			RenamePath,
			DuplicatePath
		};

		struct Action
		{
			ActionType Type = ActionType::None;
			std::filesystem::path Path;
			std::filesystem::path DestinationPath;
		};

		ContentBrowserPanel();

		void OnImGuiRender();
		void SetRootDirectory(const std::filesystem::path& rootDirectory);
		Action ConsumePendingAction();
		void NotifyPathDeleted(const std::filesystem::path& relativePath);
		void NotifyPathRenamed(const std::filesystem::path& oldRelativePath, const std::filesystem::path& newRelativePath);
		void NotifyPathCreated(const std::filesystem::path& relativePath);
		std::filesystem::path GetSelectedPath() const { return m_SelectedPath; }

	private:
		void DrawBreadcrumbs();
		void DrawDirectoryEntry(const std::filesystem::directory_entry& directoryEntry, float thumbnailSize);
		void DrawCreateMenu();
		void DrawRenamePopup();
		void DrawNewFolderPopup();
		bool PassesSearchFilter(const std::string& filename) const;
		static std::string SanitizeSinglePathSegment(const std::string& rawValue);
		static bool IsValidAssetNameInput(const std::string& value);

	private:
		std::filesystem::path m_RootDirectory;
		std::filesystem::path m_CurrentDirectory;
		std::filesystem::path m_SelectedPath;
		std::shared_ptr<Texture2D> m_DirectoryIcon;
		std::shared_ptr<Texture2D> m_FileIcon;
		Action m_PendingAction;
		std::string m_SearchBuffer;
		std::filesystem::path m_RenameTargetPath;
		std::string m_RenameBuffer;
		std::string m_NewFolderBuffer;
	};
}
