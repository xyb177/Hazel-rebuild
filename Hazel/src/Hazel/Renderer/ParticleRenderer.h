#pragma once

#include "Hazel/Core/Base.h"
#include "Hazel/Renderer/EditorCamera.h"
#include "Hazel/Renderer/Scene3DRenderDriver.h"
#include "Hazel/Scene/SceneCamera.h"

namespace Hazel
{
	struct ParticleRenderDebugStats
	{
		uint32_t SubmittedEmitterCount = 0;
		uint32_t ActiveParticleCount = 0;
		uint32_t DrawnParticleCount = 0;
	};

	class ParticleRenderer
	{
	public:
		static void Init();
		static void Shutdown();

		static void Render(const EditorCamera& camera, const Scene3DFrameData& frameData, float timeSeconds);
		static void Render(const Camera& camera, const glm::mat4& transform, const Scene3DFrameData& frameData, float timeSeconds);
		static void Render(const glm::mat4& projection, const glm::mat4& view, const Scene3DFrameData& frameData, float timeSeconds);
		static ParticleRenderDebugStats GetDebugStats();
	};
}
