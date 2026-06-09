#include "hzpch.h"
#include "SceneRenderExtensions.h"

#include <algorithm>

namespace Hazel
{
	std::vector<SceneRenderFeatureRequest> SceneRenderExtensions::CollectFeatureRequests(const std::shared_ptr<Scene>& scene)
	{
		std::vector<SceneRenderFeatureRequest> requests;
		if (!scene)
			return requests;

		auto view = scene->m_Registry.view<IDComponent, TagComponent, RenderFeatureBridgeComponent>();

		for (auto entityHandle : view)
		{
			const auto& id = view.get<IDComponent>(entityHandle);
			const auto& tag = view.get<TagComponent>(entityHandle);
			const auto& bridge = view.get<RenderFeatureBridgeComponent>(entityHandle);
			SceneRenderFeatureRequest request;
			request.EntityID = id.ID;
			request.EntityName = tag.Tag;
			request.Bridge = bridge;
			requests.push_back(std::move(request));
		}

		return requests;
	}

	SceneRenderFeatureSummary SceneRenderExtensions::BuildFeatureSummary(const std::shared_ptr<Scene>& scene)
	{
		SceneRenderFeatureSummary summary;
		const auto requests = CollectFeatureRequests(scene);
		summary.RequestCount = (uint32_t)requests.size();

		for (const auto& request : requests)
		{
			summary.HasShadows = summary.HasShadows || request.Bridge.EnableShadows;
			summary.HasBloom = summary.HasBloom || request.Bridge.EnableBloom;
			summary.HasSkybox = summary.HasSkybox || request.Bridge.EnableSkybox;
			summary.HasWater = summary.HasWater || request.Bridge.EnableWater;
			summary.HasFog = summary.HasFog || request.Bridge.EnableFog;
			summary.HasTerrain = summary.HasTerrain || request.Bridge.EnableTerrain;
			summary.HasParticles = summary.HasParticles || request.Bridge.EnableParticles;
			summary.HasEnvironment = summary.HasEnvironment || request.Bridge.EnableEnvironment;

			if (!request.Bridge.ExternalProfile.empty() && request.Bridge.ExternalProfile != "None")
			{
				if (std::find(summary.ExternalProfiles.begin(), summary.ExternalProfiles.end(), request.Bridge.ExternalProfile) == summary.ExternalProfiles.end())
					summary.ExternalProfiles.push_back(request.Bridge.ExternalProfile);
			}
		}

		return summary;
	}
}
