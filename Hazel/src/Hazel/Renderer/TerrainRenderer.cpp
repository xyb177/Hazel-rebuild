#include "hzpch.h"
#include "TerrainRenderer.h"

#include "Hazel/Renderer/Buffer.h"
#include "Hazel/Project/Project.h"
#include "Hazel/Renderer/Shader.h"
#include "Hazel/Renderer/Texture.h"
#include "Hazel/Renderer/VertexArray.h"

#include <glad/glad.h>

namespace Hazel
{
	namespace
	{
		constexpr uint32_t kTerrainBackgroundTextureSlot = 0;
		constexpr uint32_t kTerrainRTextureSlot = 1;
		constexpr uint32_t kTerrainGTextureSlot = 2;
		constexpr uint32_t kTerrainBTextureSlot = 3;
		constexpr uint32_t kTerrainBlendMapTextureSlot = 4;
		constexpr uint32_t kTerrainHeightmapTextureSlot = 5;
		constexpr uint32_t kTerrainShadowTextureSlot = 6;
		constexpr uint32_t kTerrainGridResolution = 128;

		struct TerrainRendererData
		{
			std::shared_ptr<Shader> Shader;
			Ref<VertexArray> GridVertexArray;
			uint32_t GridIndexCount = 0;
			TerrainRenderDebugStats DebugStats;
			glm::vec4 ClipPlane = glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f);
			Ref<Texture2D> FallbackBackgroundTexture;
			Ref<Texture2D> FallbackLayerTexture;
			Ref<Texture2D> FallbackBlendMapTexture;
			Ref<Texture2D> FallbackHeightmapTexture;
			std::unordered_map<std::string, Ref<Texture2D>> TextureCache;
		};

		TerrainRendererData* s_Data = nullptr;
		bool s_Initialized = false;

		constexpr const char* kTerrainVertex = R"(
#version 450 core
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec2 a_TexCoord;

uniform mat4 u_ViewProjection;
uniform mat4 u_Transform;
uniform mat4 u_LightSpaceMatrix;
uniform sampler2D u_HeightmapTexture;
uniform bool u_UseHeightmap;
uniform vec2 u_HeightRange;
uniform vec2 u_HeightmapTexelSize;

out vec3 v_WorldPosition;
out vec3 v_Normal;
out vec4 v_LightSpacePosition;
out vec2 v_TexCoord;

void main()
{
    float sampledHeight = u_UseHeightmap ? texture(u_HeightmapTexture, a_TexCoord).r : 0.0;
    float height = mix(u_HeightRange.x, u_HeightRange.y, sampledHeight);
    vec3 localNormal = vec3(0.0, 1.0, 0.0);
    if (u_UseHeightmap)
    {
        vec2 leftUV = clamp(a_TexCoord - vec2(u_HeightmapTexelSize.x, 0.0), vec2(0.0), vec2(1.0));
        vec2 rightUV = clamp(a_TexCoord + vec2(u_HeightmapTexelSize.x, 0.0), vec2(0.0), vec2(1.0));
        vec2 downUV = clamp(a_TexCoord - vec2(0.0, u_HeightmapTexelSize.y), vec2(0.0), vec2(1.0));
        vec2 upUV = clamp(a_TexCoord + vec2(0.0, u_HeightmapTexelSize.y), vec2(0.0), vec2(1.0));

        float leftHeight = mix(u_HeightRange.x, u_HeightRange.y, texture(u_HeightmapTexture, leftUV).r);
        float rightHeight = mix(u_HeightRange.x, u_HeightRange.y, texture(u_HeightmapTexture, rightUV).r);
        float downHeight = mix(u_HeightRange.x, u_HeightRange.y, texture(u_HeightmapTexture, downUV).r);
        float upHeight = mix(u_HeightRange.x, u_HeightRange.y, texture(u_HeightmapTexture, upUV).r);

        vec3 tangentX = vec3(max(u_HeightmapTexelSize.x, 0.0001), rightHeight - leftHeight, 0.0);
        vec3 tangentZ = vec3(0.0, upHeight - downHeight, max(u_HeightmapTexelSize.y, 0.0001));
        localNormal = normalize(cross(tangentZ, tangentX));
    }

    vec3 localPosition = vec3(a_Position.x, height, a_Position.z);
    vec4 worldPosition = u_Transform * vec4(localPosition, 1.0);
    v_WorldPosition = worldPosition.xyz;
    v_Normal = normalize(mat3(transpose(inverse(u_Transform))) * localNormal);
    v_LightSpacePosition = u_LightSpaceMatrix * worldPosition;
    v_TexCoord = a_TexCoord;
    gl_Position = u_ViewProjection * worldPosition;
}
)";

		constexpr const char* kTerrainFragment = R"(
#version 450 core
layout(location = 0) out vec4 color;

in vec3 v_WorldPosition;
in vec3 v_Normal;
in vec4 v_LightSpacePosition;
in vec2 v_TexCoord;

uniform vec4 u_TintColor;
uniform vec3 u_CameraPosition;
uniform vec4 u_FogColor;
uniform float u_FogDensity;
uniform float u_FogGradient;
uniform float u_Tiling;
uniform sampler2D u_BackgroundTexture;
uniform sampler2D u_RTexture;
uniform sampler2D u_GTexture;
uniform sampler2D u_BTexture;
uniform sampler2D u_BlendMapTexture;
uniform bool u_UseBlendMap;
uniform bool u_UseLayerTextures;

uniform bool u_HasDirectionalLight;
uniform vec3 u_DirectionalLightDirection;
uniform vec4 u_DirectionalLightColor;
uniform float u_DirectionalLightIntensity;
uniform float u_DirectionalShadowStrength;
uniform bool u_DirectionalShadowsEnabled;
uniform sampler2D u_DirectionalShadowMap;
uniform float u_DirectionalShadowBias;
uniform float u_DirectionalShadowNormalBias;
uniform float u_DirectionalShadowSoftness;
uniform int u_DirectionalShadowPCFRadius;
uniform vec2 u_DirectionalShadowTexelSize;
uniform vec4 u_ClipPlane;

float ComputeDirectionalShadow(vec3 normal, vec3 lightDir)
{
    if (!u_DirectionalShadowsEnabled)
        return 0.0;

    vec3 projected = v_LightSpacePosition.xyz / max(v_LightSpacePosition.w, 0.0001);
    projected = projected * 0.5 + 0.5;
    if (projected.z > 1.0 || projected.x < 0.0 || projected.x > 1.0 || projected.y < 0.0 || projected.y > 1.0)
        return 0.0;

    float ndotl = max(dot(normal, lightDir), 0.0);
    float bias = max(u_DirectionalShadowBias + (1.0 - ndotl) * u_DirectionalShadowNormalBias, u_DirectionalShadowBias);
    int radius = clamp(u_DirectionalShadowPCFRadius, 0, 4);
    float texelScale = max(u_DirectionalShadowSoftness, 0.0);
    float shadow = 0.0;
    float totalWeight = 0.0;

    for (int x = -4; x <= 4; x++)
    {
        if (abs(x) > radius)
            continue;
        for (int y = -4; y <= 4; y++)
        {
            if (abs(y) > radius)
                continue;

            vec2 offset = vec2(x, y) * u_DirectionalShadowTexelSize * max(texelScale, 0.5);
            float closestDepth = texture(u_DirectionalShadowMap, projected.xy + offset).r;
            shadow += projected.z - bias > closestDepth ? 1.0 : 0.0;
            totalWeight += 1.0;
        }
    }

    return totalWeight > 0.0 ? shadow / totalWeight : 0.0;
}

void main()
{
    if (dot(vec4(v_WorldPosition, 1.0), u_ClipPlane) < 0.0)
        discard;

    vec3 normal = normalize(v_Normal);
    vec2 tiledUV = v_TexCoord * max(u_Tiling, 0.0001);
    vec3 terrainColor = u_TintColor.rgb;
    if (u_UseLayerTextures)
    {
        vec4 blendMap = u_UseBlendMap ? texture(u_BlendMapTexture, v_TexCoord) : vec4(0.0, 0.0, 0.0, 1.0);
        float backAmount = clamp(1.0 - (blendMap.r + blendMap.g + blendMap.b), 0.0, 1.0);
        vec3 background = texture(u_BackgroundTexture, tiledUV).rgb * backAmount;
        vec3 layerR = texture(u_RTexture, tiledUV).rgb * blendMap.r;
        vec3 layerG = texture(u_GTexture, tiledUV).rgb * blendMap.g;
        vec3 layerB = texture(u_BTexture, tiledUV).rgb * blendMap.b;
        terrainColor = background + layerR + layerG + layerB;
    }
    terrainColor *= u_TintColor.rgb;

    vec3 lighting = 0.18 * terrainColor;
    if (u_HasDirectionalLight)
    {
        vec3 lightDir = normalize(-u_DirectionalLightDirection);
        float diffuse = max(dot(normal, lightDir), 0.0);
        float shadowFactor = ComputeDirectionalShadow(normal, lightDir) * clamp(u_DirectionalShadowStrength, 0.0, 1.0);
        vec3 litContribution = terrainColor * diffuse * u_DirectionalLightColor.rgb * u_DirectionalLightIntensity;
        lighting += litContribution * (1.0 - shadowFactor);
    }

    float viewDistance = length(u_CameraPosition - v_WorldPosition);
    float fogFactor = exp(-pow(viewDistance * max(u_FogDensity, 0.0), max(u_FogGradient, 0.0001)));
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    vec3 finalColor = mix(u_FogColor.rgb, clamp(lighting, 0.0, 1.0), fogFactor);
    color = vec4(finalColor, u_TintColor.a);
}
)";

		void CreatePlaneGeometry()
		{
			if (!s_Data || s_Data->GridVertexArray)
				return;

			std::vector<float> vertices;
			std::vector<uint32_t> indices;
			vertices.reserve(kTerrainGridResolution * kTerrainGridResolution * 5);
			indices.reserve((kTerrainGridResolution - 1) * (kTerrainGridResolution - 1) * 6);

			for (uint32_t z = 0; z < kTerrainGridResolution; z++)
			{
				for (uint32_t x = 0; x < kTerrainGridResolution; x++)
				{
					const float xRatio = static_cast<float>(x) / static_cast<float>(kTerrainGridResolution - 1);
					const float zRatio = static_cast<float>(z) / static_cast<float>(kTerrainGridResolution - 1);
					vertices.push_back(xRatio - 0.5f);
					vertices.push_back(0.0f);
					vertices.push_back(zRatio - 0.5f);
					vertices.push_back(xRatio);
					vertices.push_back(zRatio);
				}
			}

			for (uint32_t z = 0; z + 1 < kTerrainGridResolution; z++)
			{
				for (uint32_t x = 0; x + 1 < kTerrainGridResolution; x++)
				{
					const uint32_t topLeft = z * kTerrainGridResolution + x;
					const uint32_t topRight = topLeft + 1;
					const uint32_t bottomLeft = (z + 1) * kTerrainGridResolution + x;
					const uint32_t bottomRight = bottomLeft + 1;

					indices.push_back(topLeft);
					indices.push_back(bottomLeft);
					indices.push_back(topRight);
					indices.push_back(topRight);
					indices.push_back(bottomLeft);
					indices.push_back(bottomRight);
				}
			}

			s_Data->GridVertexArray = VertexArray::Create();
			auto vertexBuffer = VertexBuffer::Create(vertices.data(), static_cast<uint32_t>(vertices.size() * sizeof(float)));
			vertexBuffer->SetLayout({
				{ ShaderDataType::Float3, "a_Position" },
				{ ShaderDataType::Float2, "a_TexCoord" }
			});
			s_Data->GridVertexArray->AddVertexBuffer(vertexBuffer);
			auto indexBuffer = IndexBuffer::Create(indices.data(), static_cast<uint32_t>(indices.size()));
			s_Data->GridVertexArray->SetIndexBuffer(indexBuffer);
			s_Data->GridIndexCount = static_cast<uint32_t>(indices.size());
		}

		Ref<Texture2D> BuildSolidTexture(const glm::vec4& color)
		{
			TextureSpecification specification;
			specification.Width = 1;
			specification.Height = 1;
			specification.Format = ImageFormat::RGBA8;
			auto texture = Texture2D::Create(specification);

			uint8_t pixel[] = {
				static_cast<uint8_t>(glm::clamp(color.r, 0.0f, 1.0f) * 255.0f),
				static_cast<uint8_t>(glm::clamp(color.g, 0.0f, 1.0f) * 255.0f),
				static_cast<uint8_t>(glm::clamp(color.b, 0.0f, 1.0f) * 255.0f),
				static_cast<uint8_t>(glm::clamp(color.a, 0.0f, 1.0f) * 255.0f)
			};
			texture->SetData(pixel, sizeof(pixel));
			return texture;
		}

		Ref<Texture2D> ResolveTerrainTexture(const std::string& assetPath, const Ref<Texture2D>& fallbackTexture)
		{
			if (!s_Data || assetPath.empty())
				return fallbackTexture;

			std::filesystem::path resolvedPath = assetPath;
			if (Project::HasActive() && Project::IsAssetRelativePath(resolvedPath))
				resolvedPath = Project::GetAssetFileSystemPath(resolvedPath);

			const std::string cacheKey = resolvedPath.lexically_normal().string();
			if (cacheKey.empty())
				return fallbackTexture;

			auto cacheIt = s_Data->TextureCache.find(cacheKey);
			if (cacheIt != s_Data->TextureCache.end())
				return cacheIt->second ? cacheIt->second : fallbackTexture;

			auto texture = Texture2D::Create(cacheKey);
			if (!texture || !texture->IsLoaded())
			{
				s_Data->TextureCache[cacheKey] = nullptr;
				return fallbackTexture;
			}

			s_Data->TextureCache[cacheKey] = texture;
			return texture;
		}

		void ResetDebugStats()
		{
			if (s_Data)
				s_Data->DebugStats = {};
		}

		void ApplyDirectionalLightUniforms(const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult)
		{
			const bool hasDirectionalLight = !frameData.DirectionalLights.empty();
			s_Data->Shader->SetInt("u_HasDirectionalLight", hasDirectionalLight ? 1 : 0);
			s_Data->Shader->SetMat4("u_LightSpaceMatrix", shadowResult.LightSpaceMatrix);

			if (!hasDirectionalLight)
			{
				s_Data->Shader->SetFloat3("u_DirectionalLightDirection", glm::vec3(0.0f, -1.0f, 0.0f));
				s_Data->Shader->SetFloat4("u_DirectionalLightColor", glm::vec4(0.0f));
				s_Data->Shader->SetFloat("u_DirectionalLightIntensity", 0.0f);
				s_Data->Shader->SetFloat("u_DirectionalShadowStrength", 0.0f);
				s_Data->Shader->SetFloat("u_DirectionalShadowBias", 0.0f);
				s_Data->Shader->SetFloat("u_DirectionalShadowNormalBias", 0.0f);
				s_Data->Shader->SetFloat("u_DirectionalShadowSoftness", 0.0f);
				s_Data->Shader->SetInt("u_DirectionalShadowPCFRadius", 0);
				s_Data->Shader->SetInt("u_DirectionalShadowsEnabled", 0);
				s_Data->Shader->SetFloat2("u_DirectionalShadowTexelSize", { 0.0f, 0.0f });
				return;
			}

			const auto& light = frameData.DirectionalLights.front();
			s_Data->Shader->SetFloat3("u_DirectionalLightDirection", light.Direction);
			s_Data->Shader->SetFloat4("u_DirectionalLightColor", light.Color);
			s_Data->Shader->SetFloat("u_DirectionalLightIntensity", light.Intensity);
			s_Data->Shader->SetFloat("u_DirectionalShadowStrength", shadowResult.ShadowStrength);
			s_Data->Shader->SetFloat("u_DirectionalShadowBias", shadowResult.ShadowBias);
			s_Data->Shader->SetFloat("u_DirectionalShadowNormalBias", shadowResult.ShadowNormalBias);
			s_Data->Shader->SetFloat("u_DirectionalShadowSoftness", shadowResult.ShadowSoftness);
			s_Data->Shader->SetInt("u_DirectionalShadowPCFRadius", glm::clamp(shadowResult.ShadowPCFSamples / 2, 0, 4));

			if (shadowResult.DepthTextureRendererID != 0 && shadowResult.DepthMapResolution > 0)
			{
				glActiveTexture(GL_TEXTURE0 + kTerrainShadowTextureSlot);
				glBindTexture(GL_TEXTURE_2D, shadowResult.DepthTextureRendererID);
				s_Data->Shader->SetInt("u_DirectionalShadowsEnabled", 1);
				const float texelSize = 1.0f / static_cast<float>(shadowResult.DepthMapResolution);
				s_Data->Shader->SetFloat2("u_DirectionalShadowTexelSize", { texelSize, texelSize });
			}
			else
			{
				s_Data->Shader->SetInt("u_DirectionalShadowsEnabled", 0);
				s_Data->Shader->SetFloat2("u_DirectionalShadowTexelSize", { 0.0f, 0.0f });
			}
		}

		void RenderTerrainInternal(const glm::mat4& viewProjection, const glm::vec3& cameraPosition, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult)
		{
			if (!s_Initialized || !s_Data || frameData.Terrain.empty() || !s_Data->GridVertexArray || !s_Data->Shader)
				return;

			ResetDebugStats();

			s_Data->Shader->Bind();
			s_Data->Shader->SetMat4("u_ViewProjection", viewProjection);
			s_Data->Shader->SetFloat3("u_CameraPosition", cameraPosition);
			s_Data->Shader->SetFloat4("u_ClipPlane", s_Data->ClipPlane);
			if (frameData.Fog.has_value() && frameData.Fog->Enabled)
			{
				s_Data->Shader->SetFloat4("u_FogColor", frameData.Fog->Color);
				s_Data->Shader->SetFloat("u_FogDensity", frameData.Fog->Density);
				s_Data->Shader->SetFloat("u_FogGradient", frameData.Fog->Gradient);
			}
			else
			{
				s_Data->Shader->SetFloat4("u_FogColor", glm::vec4(0.0f));
				s_Data->Shader->SetFloat("u_FogDensity", 0.0f);
				s_Data->Shader->SetFloat("u_FogGradient", 1.0f);
			}

			ApplyDirectionalLightUniforms(frameData, shadowResult);
			s_Data->GridVertexArray->Bind();
			s_Data->Shader->SetInt("u_BackgroundTexture", kTerrainBackgroundTextureSlot);
			s_Data->Shader->SetInt("u_RTexture", kTerrainRTextureSlot);
			s_Data->Shader->SetInt("u_GTexture", kTerrainGTextureSlot);
			s_Data->Shader->SetInt("u_BTexture", kTerrainBTextureSlot);
			s_Data->Shader->SetInt("u_BlendMapTexture", kTerrainBlendMapTextureSlot);
			s_Data->Shader->SetInt("u_HeightmapTexture", kTerrainHeightmapTextureSlot);

			for (const auto& terrain : frameData.Terrain)
			{
				const glm::mat4 transform = terrain.Transform
					* glm::scale(glm::mat4(1.0f), glm::vec3(terrain.WorldSize.x, 1.0f, terrain.WorldSize.y));
				Ref<Texture2D> backgroundTexture = ResolveTerrainTexture(terrain.BackgroundTextureAsset, s_Data->FallbackBackgroundTexture);
				Ref<Texture2D> rTexture = ResolveTerrainTexture(terrain.RTextureAsset, s_Data->FallbackLayerTexture);
				Ref<Texture2D> gTexture = ResolveTerrainTexture(terrain.GTextureAsset, s_Data->FallbackLayerTexture);
				Ref<Texture2D> bTexture = ResolveTerrainTexture(terrain.BTextureAsset, s_Data->FallbackLayerTexture);
				Ref<Texture2D> blendMapTexture = ResolveTerrainTexture(terrain.BlendMapAsset, s_Data->FallbackBlendMapTexture);
				Ref<Texture2D> heightmapTexture = ResolveTerrainTexture(terrain.HeightmapAsset, s_Data->FallbackHeightmapTexture);

				backgroundTexture->Bind(kTerrainBackgroundTextureSlot);
				rTexture->Bind(kTerrainRTextureSlot);
				gTexture->Bind(kTerrainGTextureSlot);
				bTexture->Bind(kTerrainBTextureSlot);
				blendMapTexture->Bind(kTerrainBlendMapTextureSlot);
				heightmapTexture->Bind(kTerrainHeightmapTextureSlot);

				s_Data->Shader->SetMat4("u_Transform", transform);
				s_Data->Shader->SetFloat4("u_TintColor", terrain.TintColor);
				s_Data->Shader->SetFloat("u_Tiling", terrain.Tiling);
				s_Data->Shader->SetFloat2("u_HeightRange", terrain.HeightRange);
			s_Data->Shader->SetInt("u_UseBlendMap", terrain.BlendMapAsset.empty() ? 0 : 1);
			s_Data->Shader->SetInt("u_UseLayerTextures", (!terrain.BackgroundTextureAsset.empty() || !terrain.RTextureAsset.empty() || !terrain.GTextureAsset.empty() || !terrain.BTextureAsset.empty()) ? 1 : 0);
			s_Data->Shader->SetInt("u_UseHeightmap", terrain.HeightmapAsset.empty() ? 0 : 1);
			if (!terrain.HeightmapAsset.empty())
				s_Data->Shader->SetFloat2("u_HeightmapTexelSize", { 1.0f / glm::max(static_cast<float>(heightmapTexture->GetWidth()), 1.0f), 1.0f / glm::max(static_cast<float>(heightmapTexture->GetHeight()), 1.0f) });
			else
				s_Data->Shader->SetFloat2("u_HeightmapTexelSize", { 0.0f, 0.0f });
			glDrawElements(GL_TRIANGLES, s_Data->GridIndexCount, GL_UNSIGNED_INT, nullptr);

				s_Data->DebugStats.SubmittedTerrainCount++;
				if (terrain.ReceiveShadows && shadowResult.Enabled && shadowResult.DepthTextureRendererID != 0)
					s_Data->DebugStats.ShadowedTerrainCount++;
			}
		}
	}

	void TerrainRenderer::Init()
	{
		if (s_Initialized)
			return;

		s_Data = new TerrainRendererData();
		s_Data->Shader = Shader::Create("TerrainRenderer_Main", kTerrainVertex, kTerrainFragment);
		s_Data->Shader->Bind();
		s_Data->Shader->SetInt("u_DirectionalShadowMap", kTerrainShadowTextureSlot);
		s_Data->FallbackBackgroundTexture = BuildSolidTexture({ 0.42f, 0.50f, 0.38f, 1.0f });
		s_Data->FallbackLayerTexture = BuildSolidTexture({ 0.62f, 0.56f, 0.42f, 1.0f });
		s_Data->FallbackBlendMapTexture = BuildSolidTexture({ 0.0f, 0.0f, 0.0f, 1.0f });
		s_Data->FallbackHeightmapTexture = BuildSolidTexture({ 0.5f, 0.5f, 0.5f, 1.0f });
		CreatePlaneGeometry();
		s_Initialized = true;
	}

	void TerrainRenderer::Shutdown()
	{
		delete s_Data;
		s_Data = nullptr;
		s_Initialized = false;
	}

	void TerrainRenderer::SetClipPlane(const glm::vec4& clipPlane)
	{
		if (!s_Data)
			Init();

		s_Data->ClipPlane = clipPlane;
	}

	void TerrainRenderer::ClearClipPlane()
	{
		SetClipPlane(glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f));
	}

	void TerrainRenderer::Render(const EditorCamera& camera, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult)
	{
		RenderTerrainInternal(camera.GetViewProjection(), camera.GetPosition(), frameData, shadowResult);
	}

	void TerrainRenderer::Render(const Camera& camera, const glm::mat4& transform, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult)
	{
		RenderTerrainInternal(camera.GetProjection() * glm::inverse(transform), glm::vec3(transform[3]), frameData, shadowResult);
	}

	void TerrainRenderer::Render(const glm::mat4& viewProjection, const glm::vec3& cameraPosition, const Scene3DFrameData& frameData, const ShadowRenderResult& shadowResult)
	{
		RenderTerrainInternal(viewProjection, cameraPosition, frameData, shadowResult);
	}

	TerrainRenderDebugStats TerrainRenderer::GetDebugStats()
	{
		if (!s_Data)
			return {};
		return s_Data->DebugStats;
	}
}
