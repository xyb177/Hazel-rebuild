#include "hzpch.h"
#include "ShadowRenderer.h"

#include "Hazel/Renderer/Buffer.h"
#include "Hazel/Renderer/Mesh.h"
#include "Hazel/Renderer/Shader.h"
#include "Hazel/Renderer/VertexArray.h"

#include <glad/glad.h>

#include <array>
#include <limits>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Hazel
{
	namespace
	{
		bool s_Initialized = false;
		constexpr uint32_t kShadowMapResolution = 2048;

		struct ShadowRendererData
		{
			uint32_t FramebufferRendererID = 0;
			uint32_t DepthTextureRendererID = 0;
			std::shared_ptr<Shader> DepthShader;
			Ref<VertexArray> ShadowPlaneVertexArray;
			uint32_t ShadowPlaneIndexCount = 0;
		};

		ShadowRendererData* s_Data = nullptr;

		struct WorldBounds
		{
			glm::vec3 Min = glm::vec3(std::numeric_limits<float>::max());
			glm::vec3 Max = glm::vec3(std::numeric_limits<float>::lowest());
			bool Valid = false;
		};

		struct ProjectionInfo
		{
			bool Valid = false;
			bool Perspective = false;
			float NearClip = 0.0f;
			float FarClip = 0.0f;
		};

		void IncludePoint(WorldBounds& bounds, const glm::vec3& point)
		{
			bounds.Min = glm::min(bounds.Min, point);
			bounds.Max = glm::max(bounds.Max, point);
			bounds.Valid = true;
		}

		void IncludeTransformedUnitCube(WorldBounds& bounds, const glm::mat4& transform)
		{
			for (int x = -1; x <= 1; x += 2)
			{
				for (int y = -1; y <= 1; y += 2)
				{
					for (int z = -1; z <= 1; z += 2)
					{
						const glm::vec3 corner = glm::vec3(transform * glm::vec4(0.5f * (float)x, 0.5f * (float)y, 0.5f * (float)z, 1.0f));
						IncludePoint(bounds, corner);
					}
				}
			}
		}

		void IncludeTransformedPlane(WorldBounds& bounds, const glm::mat4& transform, const glm::vec2& size, float yOffset = 0.0f)
		{
			const std::array<glm::vec3, 4> localCorners = {
				glm::vec3(-0.5f * size.x, yOffset, -0.5f * size.y),
				glm::vec3( 0.5f * size.x, yOffset, -0.5f * size.y),
				glm::vec3( 0.5f * size.x, yOffset,  0.5f * size.y),
				glm::vec3(-0.5f * size.x, yOffset,  0.5f * size.y)
			};

			for (const auto& corner : localCorners)
				IncludePoint(bounds, glm::vec3(transform * glm::vec4(corner, 1.0f)));
		}

		std::array<glm::vec3, 8> ComputeFrustumCornersWorldSpace(const glm::mat4& projection, const glm::mat4& view)
		{
			const glm::mat4 inverseViewProjection = glm::inverse(projection * view);
			std::array<glm::vec3, 8> corners{};
			size_t index = 0;
			for (int x = 0; x < 2; x++)
			{
				for (int y = 0; y < 2; y++)
				{
					for (int z = 0; z < 2; z++)
					{
						const glm::vec4 point = inverseViewProjection * glm::vec4(
							x == 0 ? -1.0f : 1.0f,
							y == 0 ? -1.0f : 1.0f,
							z == 0 ? -1.0f : 1.0f,
							1.0f);
						corners[index++] = glm::vec3(point) / point.w;
					}
				}
			}
			return corners;
		}

		ProjectionInfo TryExtractProjectionInfo(const glm::mat4& projection)
		{
			ProjectionInfo info;
			const float epsilon = 1.0e-4f;

			if (glm::abs(projection[2][3] + 1.0f) < epsilon && glm::abs(projection[3][3]) < epsilon)
			{
				const float m22 = projection[2][2];
				const float m32 = projection[3][2];
				const float nearClip = m32 / (m22 - 1.0f);
				const float farClip = m32 / (m22 + 1.0f);
				if (nearClip > 0.0f && farClip > nearClip)
				{
					info.Valid = true;
					info.Perspective = true;
					info.NearClip = nearClip;
					info.FarClip = farClip;
				}
				return info;
			}

			if (glm::abs(projection[3][3] - 1.0f) < epsilon)
			{
				const float m22 = projection[2][2];
				const float m32 = projection[3][2];
				if (glm::abs(m22) > epsilon)
				{
					const float nearClip = (m32 + 1.0f) / m22;
					const float farClip = (m32 - 1.0f) / m22;
					if (farClip > nearClip)
					{
						info.Valid = true;
						info.Perspective = false;
						info.NearClip = nearClip;
						info.FarClip = farClip;
					}
				}
			}

			return info;
		}

		std::array<glm::vec3, 8> ClampFrustumCornersToDistance(
			const std::array<glm::vec3, 8>& corners,
			const ProjectionInfo& projectionInfo,
			float maxDistance)
		{
			if (!projectionInfo.Valid || !projectionInfo.Perspective || maxDistance <= 0.0f || projectionInfo.FarClip <= projectionInfo.NearClip)
				return corners;

			const float clampedFarDistance = glm::clamp(maxDistance, projectionInfo.NearClip, projectionInfo.FarClip);
			const float distanceRatio = (clampedFarDistance - projectionInfo.NearClip) / (projectionInfo.FarClip - projectionInfo.NearClip);
			if (distanceRatio >= 0.999f)
				return corners;

			auto clampedCorners = corners;
			for (int index = 0; index < 4; index++)
			{
				const glm::vec3& nearCorner = corners[index];
				const glm::vec3& farCorner = corners[index + 4];
				clampedCorners[index + 4] = nearCorner + (farCorner - nearCorner) * distanceRatio;
			}

			return clampedCorners;
		}

		glm::vec3 ComputeAveragePoint(const std::array<glm::vec3, 8>& points)
		{
			glm::vec3 sum(0.0f);
			for (const auto& point : points)
				sum += point;
			return sum / static_cast<float>(points.size());
		}

		glm::vec3 MakeSafeUpVector(const glm::vec3& direction)
		{
			const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
			if (glm::abs(glm::dot(direction, worldUp)) > 0.98f)
				return glm::vec3(0.0f, 0.0f, 1.0f);
			return worldUp;
		}

		float SnapToTexel(float value, float radius)
		{
			if (radius <= 0.0f)
				return value;

			const float texelSize = (radius * 2.0f) / static_cast<float>(kShadowMapResolution);
			if (texelSize <= 0.0f)
				return value;

			return std::floor(value / texelSize) * texelSize;
		}

		WorldBounds ComputeSceneBounds(const Scene3DFrameData& frameData)
		{
			WorldBounds bounds;

			for (const auto& mesh : frameData.Meshes)
			{
				if (!mesh.CastShadows)
					continue;
				IncludeTransformedUnitCube(bounds, mesh.Transform);
			}

			for (const auto& terrain : frameData.Terrain)
			{
				if (!terrain.CastShadows)
					continue;
				IncludeTransformedPlane(bounds, terrain.Transform, terrain.WorldSize);
			}

			for (const auto& water : frameData.Water)
				IncludeTransformedPlane(bounds, water.Transform, water.Size, water.Height);

			for (const auto& emitter : frameData.ParticleEmitters)
				IncludePoint(bounds, emitter.Position);

			for (const auto& pointLight : frameData.PointLights)
				IncludePoint(bounds, pointLight.Position);

			for (const auto& probe : frameData.EnvironmentProbes)
				IncludePoint(bounds, probe.Position);

			return bounds;
		}

		constexpr const char* kShadowDepthVertex = R"(
#version 450 core
layout(location = 0) in vec3 a_Position;

uniform mat4 u_LightSpaceMatrix;
uniform mat4 u_Transform;

void main()
{
    gl_Position = u_LightSpaceMatrix * u_Transform * vec4(a_Position, 1.0);
}
)";

		constexpr const char* kShadowDepthFragment = R"(
#version 450 core

void main()
{
}
)";

		void CreateShadowFramebuffer()
		{
			if (!s_Data)
				return;

			if (s_Data->DepthTextureRendererID != 0)
			{
				glDeleteTextures(1, &s_Data->DepthTextureRendererID);
				s_Data->DepthTextureRendererID = 0;
			}

			if (s_Data->FramebufferRendererID != 0)
			{
				glDeleteFramebuffers(1, &s_Data->FramebufferRendererID);
				s_Data->FramebufferRendererID = 0;
			}

			glCreateFramebuffers(1, &s_Data->FramebufferRendererID);
			glCreateTextures(GL_TEXTURE_2D, 1, &s_Data->DepthTextureRendererID);
			glBindTexture(GL_TEXTURE_2D, s_Data->DepthTextureRendererID);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, kShadowMapResolution, kShadowMapResolution, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
			constexpr float borderColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

			glBindFramebuffer(GL_FRAMEBUFFER, s_Data->FramebufferRendererID);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_Data->DepthTextureRendererID, 0);
			glDrawBuffer(GL_NONE);
			glReadBuffer(GL_NONE);
			HZ_CORE_ASSERT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "Shadow framebuffer is incomplete!");
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
		}

		void CreateShadowPlaneGeometry()
		{
			if (!s_Data || s_Data->ShadowPlaneVertexArray)
				return;

			constexpr float vertices[] = {
				-0.5f, 0.0f, -0.5f,
				 0.5f, 0.0f, -0.5f,
				 0.5f, 0.0f,  0.5f,
				-0.5f, 0.0f,  0.5f
			};

			uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };
			s_Data->ShadowPlaneVertexArray = VertexArray::Create();
			auto vertexBuffer = VertexBuffer::Create(const_cast<float*>(vertices), sizeof(vertices));
			vertexBuffer->SetLayout({
				{ ShaderDataType::Float3, "a_Position" }
			});
			s_Data->ShadowPlaneVertexArray->AddVertexBuffer(vertexBuffer);
			auto indexBuffer = IndexBuffer::Create(indices, static_cast<uint32_t>(std::size(indices)));
			s_Data->ShadowPlaneVertexArray->SetIndexBuffer(indexBuffer);
			s_Data->ShadowPlaneIndexCount = static_cast<uint32_t>(std::size(indices));
		}

		uint32_t RenderShadowCasters(const Scene3DFrameData& frameData, const glm::mat4& lightSpaceMatrix)
		{
			if (!s_Data || !s_Data->DepthShader)
				return 0;

			s_Data->DepthShader->Bind();
			s_Data->DepthShader->SetMat4("u_LightSpaceMatrix", lightSpaceMatrix);
			uint32_t renderedCasterCount = 0;

			for (const auto& mesh : frameData.Meshes)
			{
				if (!mesh.CastShadows)
					continue;

				auto resolvedMesh = MeshLibrary::GetOrLoad(mesh.MeshAsset);
				if (!resolvedMesh || !resolvedMesh->IsValid())
					continue;

				s_Data->DepthShader->SetMat4("u_Transform", mesh.Transform);
				resolvedMesh->GetVertexArray()->Bind();
				glDrawElements(GL_TRIANGLES, resolvedMesh->GetIndexCount(), GL_UNSIGNED_INT, nullptr);
				renderedCasterCount++;
			}

			if (s_Data->ShadowPlaneVertexArray && s_Data->ShadowPlaneIndexCount > 0)
			{
				for (const auto& terrain : frameData.Terrain)
				{
					if (!terrain.CastShadows)
						continue;

					const glm::mat4 terrainShadowTransform = terrain.Transform
						* glm::scale(glm::mat4(1.0f), glm::vec3(terrain.WorldSize.x, 1.0f, terrain.WorldSize.y));
					s_Data->DepthShader->SetMat4("u_Transform", terrainShadowTransform);
					s_Data->ShadowPlaneVertexArray->Bind();
					glDrawElements(GL_TRIANGLES, s_Data->ShadowPlaneIndexCount, GL_UNSIGNED_INT, nullptr);
					renderedCasterCount++;
				}
			}

			return renderedCasterCount;
		}
	}

	void ShadowRenderer::Init()
	{
		if (s_Initialized)
			return;

		s_Data = new ShadowRendererData();
		s_Data->DepthShader = Shader::Create("ShadowRenderer_Depth", kShadowDepthVertex, kShadowDepthFragment);
		CreateShadowPlaneGeometry();
		CreateShadowFramebuffer();
		s_Initialized = true;
	}

	void ShadowRenderer::Shutdown()
	{
		if (s_Data)
		{
			if (s_Data->DepthTextureRendererID != 0)
				glDeleteTextures(1, &s_Data->DepthTextureRendererID);
			if (s_Data->FramebufferRendererID != 0)
				glDeleteFramebuffers(1, &s_Data->FramebufferRendererID);
			delete s_Data;
			s_Data = nullptr;
		}
		s_Initialized = false;
	}

	ShadowRenderResult ShadowRenderer::Render(const Scene3DFrameData& frameData, const glm::mat4& cameraProjection, const glm::mat4& cameraView)
	{
		ShadowRenderResult result;
		if (!s_Initialized || frameData.DirectionalLights.empty())
			return result;

		const auto& light = frameData.DirectionalLights.front();
		if (!light.CastShadows)
			return result;

		const ProjectionInfo projectionInfo = TryExtractProjectionInfo(cameraProjection);
		const auto unclampedFrustumCorners = ComputeFrustumCornersWorldSpace(cameraProjection, cameraView);
		const auto frustumCorners = ClampFrustumCornersToDistance(unclampedFrustumCorners, projectionInfo, light.ShadowDistance);
		const glm::vec3 frustumCenter = ComputeAveragePoint(frustumCorners);
		result.FrustumCenter = frustumCenter;

		WorldBounds sceneBounds = ComputeSceneBounds(frameData);
		glm::vec3 sceneCenter = frustumCenter;
		if (sceneBounds.Valid)
			sceneCenter = (sceneBounds.Min + sceneBounds.Max) * 0.5f;
		result.SceneCenter = sceneCenter;

		const glm::vec3 focusCenter = sceneBounds.Valid
			? glm::mix(frustumCenter, sceneCenter, 0.35f)
			: frustumCenter;
		result.FocusCenter = focusCenter;

		glm::vec3 lightDirection = glm::normalize(light.Direction);
		if (glm::length(lightDirection) < 0.0001f)
			lightDirection = glm::vec3(-0.35f, -1.0f, -0.15f);

		const float followDistance = glm::max(light.ShadowDistance, 10.0f);
		const glm::vec3 lightPosition = focusCenter - lightDirection * followDistance;
		const glm::mat4 lightView = glm::lookAt(lightPosition, focusCenter, MakeSafeUpVector(lightDirection));

		WorldBounds lightSpaceBounds;
		for (const auto& corner : frustumCorners)
			IncludePoint(lightSpaceBounds, glm::vec3(lightView * glm::vec4(corner, 1.0f)));

		if (sceneBounds.Valid)
		{
			for (int x = 0; x < 2; x++)
			{
				for (int y = 0; y < 2; y++)
				{
					for (int z = 0; z < 2; z++)
					{
						const glm::vec3 corner(
							x == 0 ? sceneBounds.Min.x : sceneBounds.Max.x,
							y == 0 ? sceneBounds.Min.y : sceneBounds.Max.y,
							z == 0 ? sceneBounds.Min.z : sceneBounds.Max.z);
						IncludePoint(lightSpaceBounds, glm::vec3(lightView * glm::vec4(corner, 1.0f)));
					}
				}
			}
		}

		if (!lightSpaceBounds.Valid)
			return result;

		glm::vec3 minExtents = lightSpaceBounds.Min;
		glm::vec3 maxExtents = lightSpaceBounds.Max;

		const glm::vec2 xyExtents = glm::vec2(maxExtents.x - minExtents.x, maxExtents.y - minExtents.y);
		const float radius = glm::max(glm::max(xyExtents.x, xyExtents.y) * 0.5f, 2.0f);
		const glm::vec2 centerXY = (glm::vec2(minExtents.x, minExtents.y) + glm::vec2(maxExtents.x, maxExtents.y)) * 0.5f;
		const glm::vec2 snappedCenterXY(SnapToTexel(centerXY.x, radius), SnapToTexel(centerXY.y, radius));
		minExtents.x = snappedCenterXY.x - radius;
		maxExtents.x = snappedCenterXY.x + radius;
		minExtents.y = snappedCenterXY.y - radius;
		maxExtents.y = snappedCenterXY.y + radius;

		const float depthPadding = glm::max(12.0f, followDistance * 0.4f);
		const float nearPlane = -(maxExtents.z + depthPadding);
		const float farPlane = -(minExtents.z - depthPadding);
		const glm::mat4 lightProjection = glm::ortho(minExtents.x, maxExtents.x, minExtents.y, maxExtents.y, nearPlane, farPlane);

		result.Enabled = true;
		result.LightSpaceMatrix = lightProjection * lightView;
		result.ShadowStrength = light.CastShadows ? 1.0f : 0.0f;
		result.ShadowBias = glm::max(light.ShadowBias, 0.0f);
		result.ShadowNormalBias = glm::max(light.ShadowNormalBias, 0.0f);
		result.ShadowSoftness = glm::max(light.ShadowSoftness, 0.0f);
		result.ShadowPCFSamples = glm::clamp(light.ShadowPCFSamples, 1, 9);
		result.DepthMapResolution = kShadowMapResolution;
		result.LightMinExtents = minExtents;
		result.LightMaxExtents = maxExtents;

		if (s_Data && s_Data->FramebufferRendererID != 0 && s_Data->DepthTextureRendererID != 0)
		{
			GLint previousFramebuffer = 0;
			GLint viewport[4] = { 0, 0, 0, 0 };
			GLint cullFaceMode = GL_BACK;
			GLboolean cullFaceEnabled = glIsEnabled(GL_CULL_FACE);

			glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousFramebuffer);
			glGetIntegerv(GL_VIEWPORT, viewport);
			glGetIntegerv(GL_CULL_FACE_MODE, &cullFaceMode);

			glBindFramebuffer(GL_FRAMEBUFFER, s_Data->FramebufferRendererID);
			glViewport(0, 0, static_cast<GLsizei>(kShadowMapResolution), static_cast<GLsizei>(kShadowMapResolution));
			glClear(GL_DEPTH_BUFFER_BIT);
			glEnable(GL_DEPTH_TEST);
			glEnable(GL_CULL_FACE);
			glCullFace(GL_FRONT);

			result.RenderedCasterCount = RenderShadowCasters(frameData, result.LightSpaceMatrix);

			glCullFace(cullFaceEnabled ? cullFaceMode : GL_BACK);
			if (!cullFaceEnabled)
				glDisable(GL_CULL_FACE);
			glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
			glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

			result.DepthTextureRendererID = s_Data->DepthTextureRendererID;
		}

		return result;
	}
}
