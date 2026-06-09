#include "hzpch.h"
#include "SceneRenderFeatureDriver.h"

namespace Hazel
{
	SceneRenderFrameDirectives SceneRenderFeatureDriver::BuildFrameDirectives(const std::shared_ptr<Scene>& scene)
	{
		SceneRenderFrameDirectives directives;
		directives.Summary = SceneRenderExtensions::BuildFeatureSummary(scene);

		if (directives.Summary.HasSkybox)
			directives.ClearColor = { 0.08f, 0.12f, 0.20f, 1.0f };

		if (directives.Summary.HasWater)
			directives.AccentColor = { 0.10f, 0.48f, 0.72f, 1.0f };

		if (directives.Summary.HasFog)
			directives.ClearColor = glm::mix(directives.ClearColor, glm::vec4(0.46f, 0.58f, 0.66f, 1.0f), 0.28f);

		if (directives.Summary.HasBloom)
		{
			directives.ClearColor.r += 0.02f;
			directives.ClearColor.g += 0.02f;
			directives.ClearColor.b += 0.02f;
		}

		if (directives.Summary.HasTerrain)
			directives.AccentColor = glm::mix(directives.AccentColor, glm::vec4(0.32f, 0.48f, 0.26f, 1.0f), 0.45f);

		if (directives.Summary.HasParticles)
			directives.AccentColor = glm::mix(directives.AccentColor, glm::vec4(0.78f, 0.44f, 0.18f, 1.0f), 0.30f);

		if (directives.Summary.HasShadows)
			directives.HighlightGameView = true;

		return directives;
	}
}
