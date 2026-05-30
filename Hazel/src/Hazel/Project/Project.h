#pragma once

#include "Hazel/Core/Base.h"

#include <filesystem>
#include <string>

namespace Hazel {

	struct ProjectConfig
	{
		std::string Name = "Untitled";
		std::filesystem::path StartScene;
		std::filesystem::path AssetDirectory = "assets";
		std::filesystem::path ScriptModulePath = "Binaries";
	};

	class Project
	{
	public:
		static constexpr const char* DefaultProjectName = "Hazelnut";

		static const std::filesystem::path& GetProjectDirectory()
		{
			HZ_CORE_ASSERT(s_ActiveProject, "No active project");
			return s_ActiveProject->m_ProjectDirectory;
		}

		static std::filesystem::path GetAssetDirectory()
		{
			HZ_CORE_ASSERT(s_ActiveProject, "No active project");
			return GetProjectDirectory() / s_ActiveProject->m_Config.AssetDirectory;
		}

		static std::filesystem::path GetAssetFileSystemPath(const std::filesystem::path& path)
		{
			HZ_CORE_ASSERT(s_ActiveProject, "No active project");
			HZ_CORE_ASSERT(IsAssetRelativePath(path), "Asset path must be project-relative");
			return GetAssetDirectory() / NormalizeAssetRelativePath(path);
		}

		static bool IsAssetRelativePath(const std::filesystem::path& path);
		static std::filesystem::path NormalizeAssetRelativePath(const std::filesystem::path& path);

		ProjectConfig& GetConfig() { return m_Config; }
		const ProjectConfig& GetConfig() const { return m_Config; }

		static Ref<Project> GetActive() { return s_ActiveProject; }
		static bool HasActive() { return s_ActiveProject != nullptr; }

		static Ref<Project> New();
		static Ref<Project> Load(const std::filesystem::path& path);
		static bool SaveActive(const std::filesystem::path& path);
	private:
		static std::filesystem::path ResolveDefaultAssetDirectory(const std::filesystem::path& projectDirectory);
		static void EnsureProjectDirectories(Project& project);

	private:
		ProjectConfig m_Config;
		std::filesystem::path m_ProjectDirectory;

		inline static Ref<Project> s_ActiveProject;
	};

}
