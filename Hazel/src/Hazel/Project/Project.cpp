#include "hzpch.h"
#include "Project.h"

#include "ProjectSerializer.h"

namespace Hazel {
	namespace
	{
		bool StartsWithParentTraversal(const std::filesystem::path& path)
		{
			const auto relativeString = path.generic_string();
			return relativeString == ".." || relativeString.rfind("../", 0) == 0;
		}
	}

	std::filesystem::path Project::ResolveDefaultAssetDirectory(const std::filesystem::path& projectDirectory)
	{
		const auto assetsDirectory = projectDirectory / "assets";
		if (std::filesystem::exists(assetsDirectory))
			return "assets";

		const auto hazelnutAssetsDirectory = projectDirectory / "Hazelnut" / "assets";
		if (std::filesystem::exists(hazelnutAssetsDirectory))
			return std::filesystem::path("Hazelnut") / "assets";

		return "assets";
	}

	void Project::EnsureProjectDirectories(Project& project)
	{
		if (project.m_Config.Name.empty())
			project.m_Config.Name = DefaultProjectName;
		if (project.m_Config.AssetDirectory.empty())
			project.m_Config.AssetDirectory = ResolveDefaultAssetDirectory(project.m_ProjectDirectory);
		if (project.m_Config.ScriptModulePath.empty())
			project.m_Config.ScriptModulePath = "Binaries";

		project.m_Config.AssetDirectory = project.m_Config.AssetDirectory.lexically_normal();
		std::error_code ec;
		std::filesystem::create_directories(project.m_ProjectDirectory / project.m_Config.AssetDirectory, ec);
		if (ec)
			HZ_CORE_WARN("Could not create asset directory {0}: {1}",
				(project.m_ProjectDirectory / project.m_Config.AssetDirectory).string(), ec.message());

		project.m_Config.StartScene = NormalizeAssetRelativePath(project.m_Config.StartScene);
	}

	Ref<Project> Project::New()
	{
		s_ActiveProject = CreateRef<Project>();
		s_ActiveProject->m_Config.Name = DefaultProjectName;
		s_ActiveProject->m_ProjectDirectory = std::filesystem::current_path();
		s_ActiveProject->m_Config.AssetDirectory = ResolveDefaultAssetDirectory(s_ActiveProject->m_ProjectDirectory);
		s_ActiveProject->m_Config.ScriptModulePath = "Binaries";
		EnsureProjectDirectories(*s_ActiveProject);
		return s_ActiveProject;
	}

	Ref<Project> Project::Load(const std::filesystem::path& path)
	{
		Ref<Project> project = CreateRef<Project>();
		project->m_ProjectDirectory = path.parent_path();

		ProjectSerializer serializer(project);
		if (!serializer.Deserialize(path))
			return nullptr;

		EnsureProjectDirectories(*project);
		s_ActiveProject = project;
		return s_ActiveProject;
	}

	bool Project::SaveActive(const std::filesystem::path& path)
	{
		if (!s_ActiveProject)
			return false;

		s_ActiveProject->m_ProjectDirectory = path.parent_path();
		EnsureProjectDirectories(*s_ActiveProject);

		ProjectSerializer serializer(s_ActiveProject);
		if (!serializer.Serialize(path))
			return false;

		s_ActiveProject->m_ProjectDirectory = path.parent_path();
		return true;
	}

	bool Project::IsAssetRelativePath(const std::filesystem::path& path)
	{
		if (path.empty() || path.is_absolute())
			return false;

		const auto normalizedPath = path.lexically_normal();
		if (normalizedPath.empty())
			return false;

		return !StartsWithParentTraversal(normalizedPath);
	}

	std::filesystem::path Project::NormalizeAssetRelativePath(const std::filesystem::path& path)
	{
		if (!IsAssetRelativePath(path))
			return {};

		return path.lexically_normal();
	}
}
