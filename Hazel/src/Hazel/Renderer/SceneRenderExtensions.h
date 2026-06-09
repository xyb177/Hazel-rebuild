#pragma once

#include "Hazel/Scene/Components.h"
#include "Hazel/Scene/Scene.h"

#include <string>
#include <vector>

namespace Hazel
{
	struct SceneRenderFeatureRequest
	{
		UUID EntityID = 0;
		std::string EntityName;
		RenderFeatureBridgeComponent Bridge;
	};

	struct SceneRenderFeatureSummary
	{
		uint32_t RequestCount = 0;
		bool HasShadows = false;
		bool HasBloom = false;
		bool HasSkybox = false;
		bool HasWater = false;
		bool HasFog = false;
		bool HasTerrain = false;
		bool HasParticles = false;
		bool HasEnvironment = false;
		std::vector<std::string> ExternalProfiles;
	};

	class SceneRenderExtensions
	{
	public:
		static std::vector<SceneRenderFeatureRequest> CollectFeatureRequests(const std::shared_ptr<Scene>& scene);
		static SceneRenderFeatureSummary BuildFeatureSummary(const std::shared_ptr<Scene>& scene);
	};
}
