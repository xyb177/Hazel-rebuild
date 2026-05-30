#include <Hazel.h>
#include <Hazel/Core/EntryPoint.h>

#include "EditorLayer.h"

#include <filesystem>

namespace Hazel {
	namespace
	{
		std::string ResolveHazelnutWorkingDirectory(const ApplicationCommandLineArgs& args)
		{
			if (args.Count <= 0 || !args.Args || !args.Args[0])
				return {};

			std::error_code ec;
			auto executablePath = std::filesystem::absolute(args[0], ec);
			if (ec)
				return {};

			auto current = executablePath.parent_path();
			for (int depth = 0; depth < 8 && !current.empty(); depth++)
			{
				const auto candidate = current / "Hazelnut";
				const auto shaderPath = candidate / "assets" / "shaders" / "Renderer2D_Quad.glsl";
				if (std::filesystem::exists(shaderPath))
					return candidate.string();

				if (current == current.parent_path())
					break;
				current = current.parent_path();
			}

			return {};
		}
	}

	class Hazelnut : public Application
	{
	public:
		Hazelnut(const ApplicationSpecification& spec)
			: Application(spec)
		{
			PushLayer(new EditorLayer());
		}
	};

	Application* CreateApplication(ApplicationCommandLineArgs args)
	{
		ApplicationSpecification spec;
		spec.Name = "Hazelnut";
		spec.CommandLineArgs = args;
		spec.WorkingDirectory = ResolveHazelnutWorkingDirectory(args);

		return new Hazelnut(spec);
	}

}
