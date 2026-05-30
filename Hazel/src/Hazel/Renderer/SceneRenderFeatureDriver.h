#pragma once

#include "Hazel/Renderer/SceneRenderExtensions.h"

#include <glm/glm.hpp>

namespace Hazel
{
	struct SceneRenderFrameDirectives
	{
		SceneRenderFeatureSummary Summary;
		glm::vec4 ClearColor = { 0.1f, 0.1f, 0.1f, 1.0f };
		glm::vec4 AccentColor = { 0.25f, 0.35f, 0.55f, 1.0f };
		bool HighlightGameView = false;
	};

	class SceneRenderFeatureDriver
	{
	public:
		static SceneRenderFrameDirectives BuildFrameDirectives(const std::shared_ptr<Scene>& scene);
	};
}
