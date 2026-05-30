#include "hzpch.h"
#include "ContentBrowserPanel.h"

#include "Hazel/Project/Project.h"
#include "Hazel/Renderer/Texture.h"

#include <imgui/imgui.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace
{
	thread_local int g_ContentBrowserBeginDisabledDepth = 0;
}

namespace ImGui
{
	inline void BeginDisabled(bool disabled = true)
	{
		if (!disabled)
			return;

		g_ContentBrowserBeginDisabledDepth++;
		PushStyleVar(ImGuiStyleVar_Alpha, GetStyle().Alpha * 0.5f);
	}

	inline void EndDisabled()
	{
		if (g_ContentBrowserBeginDisabledDepth <= 0)
			return;

		g_ContentBrowserBeginDisabledDepth--;
		PopStyleVar();
	}
}

namespace Hazel
{
	namespace
	{
		bool IsSceneFile(const std::filesystem::path& path)
		{
			return path.extension() == ".hazel";
		}

		bool IsSameOrChildPath(const std::filesystem::path& path, const std::filesystem::path& candidate)
		{
			if (path.empty() || candidate.empty())
				return false;

			const auto normalizedPath = path.lexically_normal();
			const auto normalizedCandidate = candidate.lexically_normal();
			if (normalizedPath == normalizedCandidate)
				return true;

			auto pathIt = normalizedPath.begin();
			auto candidateIt = normalizedCandidate.begin();
			for (; pathIt != normalizedPath.end() && candidateIt != normalizedCandidate.end(); ++pathIt, ++candidateIt)
			{
				if (*pathIt != *candidateIt)
					return false;
			}

			return pathIt == normalizedPath.end();
		}

		const char* GetEntryLabel(const std::filesystem::directory_entry& directoryEntry)
		{
			return directoryEntry.is_directory() ? "DIR" : "FILE";
		}
	}

	ContentBrowserPanel::ContentBrowserPanel()
	{
		SetRootDirectory(Project::HasActive() ? Project::GetAssetDirectory() : std::filesystem::current_path() / "Hazelnut" / "assets");
	}

	void ContentBrowserPanel::OnImGuiRender()
	{
		ImGui::Begin("Content Browser");

		DrawBreadcrumbs();

		ImGui::SameLine();
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
		char searchBuffer[256];
		memset(searchBuffer, 0, sizeof(searchBuffer));
		strncpy_s(searchBuffer, sizeof(searchBuffer), m_SearchBuffer.c_str(), sizeof(searchBuffer) - 1);
		if (ImGui::InputTextWithHint("##ContentBrowserSearch", "Search assets...", searchBuffer, sizeof(searchBuffer)))
			m_SearchBuffer = searchBuffer;
		ImGui::Separator();

		const float padding = 16.0f;
		const float thumbnailSize = 88.0f;
		const float cellSize = thumbnailSize + padding;
		const float panelWidth = ImGui::GetContentRegionAvail().x;
		int columnCount = (int)(panelWidth / cellSize);
		if (columnCount < 1)
			columnCount = 1;

		std::vector<std::filesystem::directory_entry> entries;
		for (const auto& entry : std::filesystem::directory_iterator(m_CurrentDirectory))
		{
			const std::string filename = entry.path().filename().string();
			if (PassesSearchFilter(filename))
				entries.push_back(entry);
		}

		std::sort(entries.begin(), entries.end(), [](const auto& left, const auto& right)
		{
			if (left.is_directory() != right.is_directory())
				return left.is_directory() > right.is_directory();

			return left.path().filename().string() < right.path().filename().string();
		});

		if (entries.empty())
		{
			ImGui::Spacing();
			if (m_SearchBuffer.empty())
			{
				ImGui::TextDisabled("This folder is empty.");
				ImGui::TextDisabled("Right click here to create a new scene.");
			}
			else
			{
				ImGui::TextDisabled("No assets match the current search.");
			}
		}
		else
		{
			ImGui::Columns(columnCount, nullptr, false);
			for (const auto& entry : entries)
			{
				DrawDirectoryEntry(entry, thumbnailSize);
				ImGui::NextColumn();
			}
			ImGui::Columns(1);
		}

		if (ImGui::BeginPopupContextWindow("ContentBrowserContext", ImGuiPopupFlags_NoOpenOverItems | ImGuiPopupFlags_MouseButtonRight))
		{
			DrawCreateMenu();

			ImGui::EndPopup();
		}

		DrawRenamePopup();
		DrawNewFolderPopup();

		ImGui::End();
	}

	void ContentBrowserPanel::SetRootDirectory(const std::filesystem::path& rootDirectory)
	{
		m_RootDirectory = rootDirectory;
		m_CurrentDirectory = rootDirectory;
		m_SelectedPath.clear();
		m_SearchBuffer.clear();
	}

	ContentBrowserPanel::Action ContentBrowserPanel::ConsumePendingAction()
	{
		Action action = m_PendingAction;
		m_PendingAction = {};
		return action;
	}

	void ContentBrowserPanel::NotifyPathDeleted(const std::filesystem::path& relativePath)
	{
		if (relativePath.empty())
			return;

		if (m_SelectedPath == relativePath || IsSameOrChildPath(relativePath, m_SelectedPath))
			m_SelectedPath.clear();

		if (m_CurrentDirectory != m_RootDirectory)
		{
			const auto currentRelative = m_CurrentDirectory.lexically_relative(m_RootDirectory);
			if (currentRelative == relativePath || IsSameOrChildPath(relativePath, currentRelative))
				m_CurrentDirectory = m_RootDirectory;
		}
	}

	void ContentBrowserPanel::NotifyPathRenamed(const std::filesystem::path& oldRelativePath, const std::filesystem::path& newRelativePath)
	{
		if (oldRelativePath.empty() || newRelativePath.empty())
			return;

		if (m_SelectedPath == oldRelativePath)
			m_SelectedPath = newRelativePath;

		if (m_CurrentDirectory != m_RootDirectory)
		{
			const auto currentRelative = m_CurrentDirectory.lexically_relative(m_RootDirectory);
			if (currentRelative == oldRelativePath)
				m_CurrentDirectory = m_RootDirectory / newRelativePath;
		}
	}

	void ContentBrowserPanel::NotifyPathCreated(const std::filesystem::path& relativePath)
	{
		if (relativePath.empty())
			return;

		m_SelectedPath = relativePath;
	}

	void ContentBrowserPanel::DrawBreadcrumbs()
	{
		if (m_CurrentDirectory != m_RootDirectory)
		{
			if (ImGui::Button("<- Back"))
			{
				m_CurrentDirectory = m_CurrentDirectory.parent_path();
				m_SelectedPath.clear();
			}
		}
		else
		{
			ImGui::BeginDisabled();
			ImGui::Button("<- Back");
			ImGui::EndDisabled();
		}

		ImGui::SameLine();

		std::vector<std::filesystem::path> crumbs;
		auto relativePath = m_CurrentDirectory.lexically_relative(m_RootDirectory);
		if (!relativePath.empty())
		{
			std::filesystem::path current;
			for (const auto& part : relativePath)
			{
				current /= part;
				crumbs.push_back(current);
			}
		}

		if (ImGui::SmallButton("assets"))
		{
			m_CurrentDirectory = m_RootDirectory;
			m_SelectedPath.clear();
		}

		for (size_t index = 0; index < crumbs.size(); index++)
		{
			ImGui::SameLine();
			ImGui::TextUnformatted("/");
			ImGui::SameLine();
			const auto& crumb = crumbs[index];
			const std::string label = crumb.filename().string();
			if (ImGui::SmallButton(label.c_str()))
			{
				m_CurrentDirectory = m_RootDirectory / crumb;
				m_SelectedPath.clear();
			}
		}
	}

	void ContentBrowserPanel::DrawDirectoryEntry(const std::filesystem::directory_entry& directoryEntry, float thumbnailSize)
	{
		const auto& path = directoryEntry.path();
		const auto relativePath = std::filesystem::relative(path, m_RootDirectory);
		const std::string filename = relativePath.filename().string();
		const bool isSelected = m_SelectedPath == relativePath;

		ImGui::PushID(filename.c_str());
		ImGui::BeginGroup();

		if (isSelected)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.36f, 0.52f, 1.0f));
		else if (directoryEntry.is_directory())
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.19f, 0.24f, 0.31f, 1.0f));
		else if (IsSceneFile(path))
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.21f, 0.28f, 0.20f, 1.0f));
		else
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.18f, 0.21f, 1.0f));

		ImGui::Button(GetEntryLabel(directoryEntry), ImVec2(thumbnailSize, thumbnailSize));
		ImGui::PopStyleColor();

		if (ImGui::IsItemClicked())
			m_SelectedPath = relativePath;

		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
		{
			const auto itemPath = relativePath.wstring();
			ImGui::SetDragDropPayload("CONTENT_BROWSER_ITEM", itemPath.c_str(), (itemPath.size() + 1) * sizeof(wchar_t));
			ImGui::TextUnformatted(filename.c_str());
			ImGui::EndDragDropSource();
		}

		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
		{
			if (directoryEntry.is_directory())
			{
				m_CurrentDirectory /= path.filename();
				m_SelectedPath.clear();
			}
			else if (IsSceneFile(path))
			{
				m_PendingAction = { ActionType::OpenScene, relativePath };
			}
		}

		if (ImGui::BeginPopupContextItem("ContentItemContext"))
		{
			m_SelectedPath = relativePath;

			if (directoryEntry.is_regular_file() && IsSceneFile(path))
			{
				if (ImGui::MenuItem("Open Scene"))
					m_PendingAction = { ActionType::OpenScene, relativePath };
			}

			if (directoryEntry.is_regular_file() || directoryEntry.is_directory())
			{
				if (ImGui::MenuItem("Rename"))
				{
					m_RenameTargetPath = relativePath;
					m_RenameBuffer = path.filename().string();
					ImGui::OpenPopup("Rename Asset");
				}

				if (ImGui::MenuItem("Duplicate"))
					m_PendingAction = { ActionType::DuplicatePath, relativePath };

				if (ImGui::MenuItem("Delete"))
					m_PendingAction = { ActionType::DeletePath, relativePath };
			}

			ImGui::EndPopup();
		}

		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + thumbnailSize);
		ImGui::TextWrapped("%s", filename.c_str());
		ImGui::PopTextWrapPos();

		ImGui::EndGroup();
		ImGui::PopID();
	}

	void ContentBrowserPanel::DrawCreateMenu()
	{
		if (ImGui::MenuItem("New Scene"))
			m_PendingAction = { ActionType::CreateScene, m_CurrentDirectory.lexically_relative(m_RootDirectory) };

		if (ImGui::MenuItem("New Folder"))
		{
			m_NewFolderBuffer = "New Folder";
			ImGui::OpenPopup("Create Folder");
		}
	}

	void ContentBrowserPanel::DrawRenamePopup()
	{
		if (!ImGui::BeginPopupModal("Rename Asset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			return;

		char renameBuffer[256];
		memset(renameBuffer, 0, sizeof(renameBuffer));
		strncpy_s(renameBuffer, sizeof(renameBuffer), m_RenameBuffer.c_str(), sizeof(renameBuffer) - 1);
		ImGui::TextUnformatted("Rename selected asset");
		if (ImGui::InputText("##RenameAssetInput", renameBuffer, sizeof(renameBuffer), ImGuiInputTextFlags_EnterReturnsTrue))
			m_RenameBuffer = renameBuffer;
		else
			m_RenameBuffer = renameBuffer;

		const bool hasName = !m_RenameBuffer.empty();
		const bool hasValidName = IsValidAssetNameInput(m_RenameBuffer);
		if (!hasName)
			ImGui::TextDisabled("Name cannot be empty.");
		else if (!hasValidName)
			ImGui::TextDisabled("Name must be a single file or folder name.");

		if (ImGui::Button("Cancel", ImVec2(110.0f, 0.0f)))
		{
			m_RenameTargetPath.clear();
			m_RenameBuffer.clear();
			ImGui::CloseCurrentPopup();
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(!hasName || !hasValidName || m_RenameTargetPath.empty());
		if (ImGui::Button("Rename", ImVec2(110.0f, 0.0f)))
		{
			const auto sanitizedName = SanitizeSinglePathSegment(m_RenameBuffer);
			if (!sanitizedName.empty())
			{
				const auto renamedRelativePath = m_RenameTargetPath.parent_path() / sanitizedName;
				m_PendingAction = { ActionType::RenamePath, m_RenameTargetPath, renamedRelativePath };
				m_RenameTargetPath.clear();
				m_RenameBuffer.clear();
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::EndDisabled();

		ImGui::EndPopup();
	}

	void ContentBrowserPanel::DrawNewFolderPopup()
	{
		if (!ImGui::BeginPopupModal("Create Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			return;

		char folderBuffer[256];
		memset(folderBuffer, 0, sizeof(folderBuffer));
		strncpy_s(folderBuffer, sizeof(folderBuffer), m_NewFolderBuffer.c_str(), sizeof(folderBuffer) - 1);
		ImGui::TextUnformatted("Create a folder in the current directory");
		if (ImGui::InputText("##CreateFolderInput", folderBuffer, sizeof(folderBuffer), ImGuiInputTextFlags_EnterReturnsTrue))
			m_NewFolderBuffer = folderBuffer;
		else
			m_NewFolderBuffer = folderBuffer;

		const bool hasName = !m_NewFolderBuffer.empty();
		const bool hasValidName = IsValidAssetNameInput(m_NewFolderBuffer);
		if (!hasName)
			ImGui::TextDisabled("Folder name cannot be empty.");
		else if (!hasValidName)
			ImGui::TextDisabled("Folder name must be a single path segment.");

		if (ImGui::Button("Cancel", ImVec2(110.0f, 0.0f)))
		{
			m_NewFolderBuffer.clear();
			ImGui::CloseCurrentPopup();
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(!hasName || !hasValidName);
		if (ImGui::Button("Create", ImVec2(110.0f, 0.0f)))
		{
			const auto sanitizedName = SanitizeSinglePathSegment(m_NewFolderBuffer);
			if (!sanitizedName.empty())
			{
				m_PendingAction = { ActionType::CreateFolder, m_CurrentDirectory.lexically_relative(m_RootDirectory) / sanitizedName };
				m_NewFolderBuffer.clear();
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::EndDisabled();

		ImGui::EndPopup();
	}

	bool ContentBrowserPanel::PassesSearchFilter(const std::string& filename) const
	{
		if (m_SearchBuffer.empty())
			return true;

		auto toLower = [](std::string value)
		{
			std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character)
			{
				return (char)std::tolower(character);
			});
			return value;
		};

		return toLower(filename).find(toLower(m_SearchBuffer)) != std::string::npos;
	}

	std::string ContentBrowserPanel::SanitizeSinglePathSegment(const std::string& rawValue)
	{
		if (rawValue.empty())
			return {};

		std::string sanitized = rawValue;
		sanitized.erase(0, sanitized.find_first_not_of(" \t\r\n"));
		sanitized.erase(sanitized.find_last_not_of(" \t\r\n") == std::string::npos ? 0 : sanitized.find_last_not_of(" \t\r\n") + 1);
		if (sanitized.empty())
			return {};

		if (sanitized == "." || sanitized == "..")
			return {};

		if (sanitized.find_first_of("\\/:*?\"<>|") != std::string::npos)
			return {};

		if (std::filesystem::path(sanitized).has_parent_path())
			return {};

		return sanitized;
	}

	bool ContentBrowserPanel::IsValidAssetNameInput(const std::string& value)
	{
		return !SanitizeSinglePathSegment(value).empty();
	}
}
