#include "hzpch.h"
#include "PostProcessRenderer.h"

namespace Hazel
{
	namespace
	{
		bool s_Initialized = false;

		glm::vec3 ApplySaturation(const glm::vec3& color, float saturation)
		{
			const float luminance = glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
			return glm::mix(glm::vec3(luminance), color, saturation);
		}
	}

	void PostProcessRenderer::Init()
	{
		s_Initialized = true;
	}

	void PostProcessRenderer::Shutdown()
	{
		s_Initialized = false;
	}

	PostProcessResult PostProcessRenderer::BuildResult(const Scene3DFrameData& frameData)
	{
		PostProcessResult result;
		if (!s_Initialized)
			return result;

		glm::vec3 baseColor(0.08f, 0.10f, 0.13f);
		if (frameData.Skybox.has_value())
			baseColor = glm::mix(baseColor, frameData.Skybox->HorizonColor, 0.45f);
		if (frameData.Fog.has_value() && frameData.Fog->Enabled)
			baseColor = glm::mix(baseColor, glm::vec3(frameData.Fog->Color), 0.35f);

		if (frameData.PostProcess.has_value())
		{
			const auto& post = frameData.PostProcess.value();
			result.Exposure = post.Exposure;
			result.BloomIntensity = post.EnableBloom ? post.BloomIntensity : 0.0f;
			result.BloomThreshold = post.BloomThreshold;
			result.Contrast = post.Contrast;
			result.Saturation = post.Saturation;

			glm::vec3 adjustedBase = baseColor * glm::max(post.Exposure, 0.0f);
			adjustedBase = ApplySaturation(adjustedBase, glm::max(post.Saturation, 0.0f));
			adjustedBase = glm::clamp((adjustedBase - 0.5f) * glm::max(post.Contrast, 0.0f) + 0.5f, 0.0f, 1.0f);
			if (post.EnableToneMapping)
				adjustedBase = adjustedBase / (adjustedBase + glm::vec3(1.0f));

			const float thresholdWeight = glm::clamp((1.1f - post.BloomThreshold) * 1.4f, 0.0f, 1.0f);
			const float bloomWeight = glm::clamp(result.BloomIntensity * thresholdWeight, 0.0f, 4.0f);
			result.BlurStrength = post.EnableBloom ? glm::clamp(0.08f + bloomWeight * 0.18f, 0.0f, 0.85f) : 0.0f;
			result.CombineStrength = post.EnableBloom ? glm::clamp(0.10f + bloomWeight * 0.22f, 0.0f, 1.0f) : 0.0f;

			const glm::vec3 brightSource = glm::max(adjustedBase - glm::vec3(post.BloomThreshold * 0.45f), glm::vec3(0.0f));
			const glm::vec3 brightColor = ApplySaturation(brightSource * (0.9f + bloomWeight * 0.35f), 1.1f);
			const glm::vec3 blurColor = glm::mix(brightColor, adjustedBase, 0.35f) * (0.45f + result.BlurStrength);
			const glm::vec3 combineColor = glm::mix(adjustedBase, brightColor + blurColor, result.CombineStrength * 0.55f);

			result.ClearColor = glm::vec4(glm::clamp(adjustedBase, 0.0f, 1.0f), 1.0f);
			result.BrightColor = glm::vec4(glm::clamp(brightColor, 0.0f, 1.0f), glm::clamp(result.BloomIntensity * 0.06f, 0.0f, 0.25f));
			result.BlurColor = glm::vec4(glm::clamp(blurColor, 0.0f, 1.0f), glm::clamp(result.BlurStrength * 0.18f, 0.0f, 0.22f));
			result.OverlayColor = glm::vec4(glm::clamp(combineColor, 0.0f, 1.0f), glm::clamp(result.CombineStrength * 0.16f, 0.0f, 0.24f));
		}
		else
		{
			result.ClearColor = glm::vec4(baseColor, 1.0f);
		}

		return result;
	}
}
