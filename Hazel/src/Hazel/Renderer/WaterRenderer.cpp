#include "hzpch.h"
#include "WaterRenderer.h"

#include "Hazel/Renderer/Buffer.h"
#include "Hazel/Project/Project.h"
#include "Hazel/Renderer/RenderCommand.h"
#include "Hazel/Renderer/Shader.h"
#include "Hazel/Renderer/Texture.h"
#include "Hazel/Renderer/VertexArray.h"

#include <glad/glad.h>

namespace Hazel
{
	namespace
	{
		constexpr uint32_t kReflectionTextureSlot = 0;
		constexpr uint32_t kRefractionTextureSlot = 1;
		constexpr uint32_t kDudvTextureSlot = 2;
		constexpr uint32_t kNormalTextureSlot = 3;
		constexpr uint32_t kRefractionDepthTextureSlot = 4;
		constexpr float kTau = 6.28318530718f;

		struct WaterRendererData
		{
			Ref<Shader> Shader;
			Ref<VertexArray> QuadVertexArray;
			Ref<Texture2D> DudvTexture;
			Ref<Texture2D> NormalTexture;
			std::unordered_map<std::string, Ref<Texture2D>> TextureCache;
			uint32_t ReflectionFramebufferRendererID = 0;
			uint32_t ReflectionTextureRendererID = 0;
			uint32_t ReflectionDepthBufferRendererID = 0;
			uint32_t RefractionFramebufferRendererID = 0;
			uint32_t RefractionTextureRendererID = 0;
			uint32_t RefractionDepthTextureRendererID = 0;
			uint32_t ReflectionWidth = 0;
			uint32_t ReflectionHeight = 0;
			uint32_t RefractionWidth = 0;
			uint32_t RefractionHeight = 0;
			GLint PreviousFramebuffer = 0;
			GLint PreviousViewport[4] = { 0, 0, 0, 0 };
			bool OffscreenPassActive = false;
		};

		WaterRendererData* s_Data = nullptr;
		bool s_Initialized = false;

		constexpr const char* kWaterVertex = R"(
#version 450 core
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec2 a_TexCoord;

uniform mat4 u_ViewProjection;
uniform mat4 u_Transform;

out vec3 v_WorldPosition;
out vec2 v_TexCoord;
out vec4 v_ClipSpace;

void main()
{
    vec4 worldPosition = u_Transform * vec4(a_Position, 1.0);
    v_WorldPosition = worldPosition.xyz;
    v_TexCoord = a_TexCoord;
    v_ClipSpace = u_ViewProjection * worldPosition;
    gl_Position = v_ClipSpace;
}
)";

		constexpr const char* kWaterFragment = R"(
#version 450 core
layout(location = 0) out vec4 color;

in vec3 v_WorldPosition;
in vec2 v_TexCoord;
in vec4 v_ClipSpace;

uniform sampler2D u_ReflectionTexture;
uniform sampler2D u_RefractionTexture;
uniform sampler2D u_DudvMap;
uniform sampler2D u_NormalMap;
uniform sampler2D u_RefractionDepthTexture;

uniform vec3 u_CameraPosition;
uniform vec3 u_LightDirection;
uniform vec4 u_LightColor;
uniform float u_LightIntensity;
uniform vec4 u_ShallowColor;
uniform vec4 u_DeepColor;
uniform float u_WaveStrength;
uniform float u_Reflectivity;
uniform float u_FresnelPower;
uniform float u_MoveFactor;
uniform float u_NearClip;
uniform float u_FarClip;

float LinearizeDepth(float depth)
{
    float z = depth * 2.0 - 1.0;
    return (2.0 * u_NearClip * u_FarClip) / (u_FarClip + u_NearClip - z * (u_FarClip - u_NearClip));
}

void main()
{
    vec2 ndc = (v_ClipSpace.xy / max(v_ClipSpace.w, 0.0001)) * 0.5 + 0.5;
    vec2 reflectionCoords = vec2(ndc.x, 1.0 - ndc.y);
    vec2 refractionCoords = ndc;

    vec2 dudvSample = texture(u_DudvMap, vec2(v_TexCoord.x + u_MoveFactor, v_TexCoord.y)).rg * 2.0 - 1.0;
    vec2 distortion = dudvSample * max(u_WaveStrength, 0.0);

    reflectionCoords = clamp(reflectionCoords + distortion, vec2(0.001), vec2(0.999));
    refractionCoords = clamp(refractionCoords + distortion, vec2(0.001), vec2(0.999));

    vec4 reflectionColor = texture(u_ReflectionTexture, reflectionCoords);
    vec4 refractionColor = texture(u_RefractionTexture, refractionCoords);

    vec3 normalSample = texture(u_NormalMap, v_TexCoord + distortion + vec2(u_MoveFactor * 0.35, u_MoveFactor * 0.2)).rgb;
    vec3 normal = normalize(vec3(normalSample.r * 2.0 - 1.0, normalSample.b * 1.6, normalSample.g * 2.0 - 1.0));

    vec3 viewDir = normalize(u_CameraPosition - v_WorldPosition);
    float fresnel = pow(clamp(dot(viewDir, normal), 0.0, 1.0), max(u_FresnelPower, 0.001));
    fresnel = clamp(1.0 - fresnel, 0.02, 0.98);

    float sceneDepth = LinearizeDepth(texture(u_RefractionDepthTexture, refractionCoords).r);
    float waterDepth = LinearizeDepth(gl_FragCoord.z);
    float depthDifference = max(sceneDepth - waterDepth, 0.0);
    float waterBlend = clamp(depthDifference / 6.0, 0.0, 1.0);

    vec4 baseColor = mix(u_ShallowColor, u_DeepColor, clamp(1.0 - waterBlend, 0.0, 1.0));
    vec4 surfaceColor = mix(refractionColor, reflectionColor, fresnel * clamp(u_Reflectivity, 0.0, 1.0));
    surfaceColor = mix(surfaceColor, baseColor, 0.28);

    vec3 lightDir = normalize(-u_LightDirection);
    float diffuse = max(dot(normal, lightDir), 0.0);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float specular = pow(max(dot(normal, halfwayDir), 0.0), 96.0) * 0.65;
    vec3 lighting = u_LightColor.rgb * u_LightIntensity * (diffuse * 0.18 + specular);

    float alpha = clamp(0.42 + waterBlend * 0.5, 0.35, 0.92);
    color = vec4(clamp(surfaceColor.rgb + lighting, 0.0, 1.0), alpha);
}
)";

		void DestroyFramebuffer(GLuint& framebuffer, GLuint& colorTexture, GLuint& depthAttachment, bool depthTexture)
		{
			if (framebuffer != 0)
				glDeleteFramebuffers(1, &framebuffer);
			if (colorTexture != 0)
				glDeleteTextures(1, &colorTexture);
			if (depthAttachment != 0)
			{
				if (depthTexture)
					glDeleteTextures(1, &depthAttachment);
				else
					glDeleteRenderbuffers(1, &depthAttachment);
			}

			framebuffer = 0;
			colorTexture = 0;
			depthAttachment = 0;
		}

		void CreateColorTextureAttachment(GLuint framebuffer, GLuint& textureRendererID, uint32_t width, uint32_t height)
		{
			glCreateTextures(GL_TEXTURE_2D, 1, &textureRendererID);
			glBindTexture(GL_TEXTURE_2D, textureRendererID);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textureRendererID, 0);
		}

		void CreateDepthRenderbufferAttachment(GLuint framebuffer, GLuint& renderbufferRendererID, uint32_t width, uint32_t height)
		{
			glCreateRenderbuffers(1, &renderbufferRendererID);
			glBindRenderbuffer(GL_RENDERBUFFER, renderbufferRendererID);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, renderbufferRendererID);
		}

		void CreateDepthTextureAttachment(GLuint framebuffer, GLuint& textureRendererID, uint32_t width, uint32_t height)
		{
			glCreateTextures(GL_TEXTURE_2D, 1, &textureRendererID);
			glBindTexture(GL_TEXTURE_2D, textureRendererID);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, textureRendererID, 0);
		}

		void CreateFramebuffer(GLuint& framebuffer, GLuint& colorTexture, GLuint& depthAttachment, uint32_t width, uint32_t height, bool depthTexture)
		{
			glCreateFramebuffers(1, &framebuffer);
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			CreateColorTextureAttachment(framebuffer, colorTexture, width, height);
			if (depthTexture)
				CreateDepthTextureAttachment(framebuffer, depthAttachment, width, height);
			else
				CreateDepthRenderbufferAttachment(framebuffer, depthAttachment, width, height);

			const GLenum colorAttachment = GL_COLOR_ATTACHMENT0;
			glDrawBuffers(1, &colorAttachment);
			HZ_CORE_ASSERT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "Water framebuffer is incomplete!");
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
		}

		void ResizeFramebufferSet(uint32_t reflectionWidth, uint32_t reflectionHeight, uint32_t refractionWidth, uint32_t refractionHeight)
		{
			if (!s_Data)
				return;

			const bool reflectionChanged = s_Data->ReflectionWidth != reflectionWidth || s_Data->ReflectionHeight != reflectionHeight;
			const bool refractionChanged = s_Data->RefractionWidth != refractionWidth || s_Data->RefractionHeight != refractionHeight;
			if (!reflectionChanged && !refractionChanged)
				return;

			DestroyFramebuffer(s_Data->ReflectionFramebufferRendererID, s_Data->ReflectionTextureRendererID, s_Data->ReflectionDepthBufferRendererID, false);
			DestroyFramebuffer(s_Data->RefractionFramebufferRendererID, s_Data->RefractionTextureRendererID, s_Data->RefractionDepthTextureRendererID, true);
			CreateFramebuffer(s_Data->ReflectionFramebufferRendererID, s_Data->ReflectionTextureRendererID, s_Data->ReflectionDepthBufferRendererID, reflectionWidth, reflectionHeight, false);
			CreateFramebuffer(s_Data->RefractionFramebufferRendererID, s_Data->RefractionTextureRendererID, s_Data->RefractionDepthTextureRendererID, refractionWidth, refractionHeight, true);
			s_Data->ReflectionWidth = reflectionWidth;
			s_Data->ReflectionHeight = reflectionHeight;
			s_Data->RefractionWidth = refractionWidth;
			s_Data->RefractionHeight = refractionHeight;
		}

		void BuildWaterQuad()
		{
			if (!s_Data || s_Data->QuadVertexArray)
				return;

			constexpr float vertices[] = {
				-0.5f, 0.0f, -0.5f, 0.0f, 0.0f,
				 0.5f, 0.0f, -0.5f, 1.0f, 0.0f,
				 0.5f, 0.0f,  0.5f, 1.0f, 1.0f,
				-0.5f, 0.0f,  0.5f, 0.0f, 1.0f
			};

			uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };
			s_Data->QuadVertexArray = VertexArray::Create();
			auto vertexBuffer = VertexBuffer::Create(const_cast<float*>(vertices), sizeof(vertices));
			vertexBuffer->SetLayout({
				{ ShaderDataType::Float3, "a_Position" },
				{ ShaderDataType::Float2, "a_TexCoord" }
			});
			s_Data->QuadVertexArray->AddVertexBuffer(vertexBuffer);
			s_Data->QuadVertexArray->SetIndexBuffer(IndexBuffer::Create(indices, static_cast<uint32_t>(std::size(indices))));
		}

		Ref<Texture2D> BuildGeneratedTexture(bool normalMap)
		{
			TextureSpecification specification;
			specification.Width = 128;
			specification.Height = 128;
			specification.Format = ImageFormat::RGBA8;
			auto texture = Texture2D::Create(specification);

			std::vector<uint8_t> pixels(specification.Width * specification.Height * 4, 255);
			for (uint32_t y = 0; y < specification.Height; y++)
			{
				for (uint32_t x = 0; x < specification.Width; x++)
				{
					const float fx = static_cast<float>(x) / static_cast<float>(specification.Width);
					const float fy = static_cast<float>(y) / static_cast<float>(specification.Height);
					const size_t index = (y * specification.Width + x) * 4;

					if (normalMap)
					{
						const float nx = 0.5f + 0.5f * std::sin((fx * 8.0f + fy * 5.0f) * kTau) * 0.12f;
						const float ny = 0.5f + 0.5f * std::cos((fy * 7.0f - fx * 3.0f) * kTau) * 0.12f;
						pixels[index + 0] = static_cast<uint8_t>(glm::clamp(nx, 0.0f, 1.0f) * 255.0f);
						pixels[index + 1] = static_cast<uint8_t>(glm::clamp(ny, 0.0f, 1.0f) * 255.0f);
						pixels[index + 2] = 255;
						pixels[index + 3] = 255;
					}
					else
					{
						const float waveA = 0.5f + 0.5f * std::sin((fx * 6.0f + fy * 2.0f) * kTau);
						const float waveB = 0.5f + 0.5f * std::cos((fy * 5.0f - fx * 4.0f) * kTau);
						pixels[index + 0] = static_cast<uint8_t>(waveA * 255.0f);
						pixels[index + 1] = static_cast<uint8_t>(waveB * 255.0f);
						pixels[index + 2] = 255;
						pixels[index + 3] = 255;
					}
				}
			}

			texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size()));
			return texture;
		}

		void BeginOffscreenPass(GLuint framebufferRendererID, uint32_t width, uint32_t height)
		{
			HZ_CORE_ASSERT(s_Data, "Water renderer must be initialized before using offscreen passes");

			if (!s_Data->OffscreenPassActive)
			{
				glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s_Data->PreviousFramebuffer);
				glGetIntegerv(GL_VIEWPORT, s_Data->PreviousViewport);
				s_Data->OffscreenPassActive = true;
			}

			glBindFramebuffer(GL_FRAMEBUFFER, framebufferRendererID);
			glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
			glEnable(GL_DEPTH_TEST);
			glClearColor(0.08f, 0.11f, 0.16f, 1.0f);
			glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		}

		Ref<Texture2D> ResolveWaterTexture(const std::string& assetPath, const Ref<Texture2D>& fallbackTexture)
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

		void RenderWaterSurfaceInternal(const glm::mat4& viewProjection, const glm::vec3& cameraPosition, float nearClip, float farClip, const Scene3DFrameData& frameData, float timeSeconds)
		{
			if (!s_Initialized || !s_Data || frameData.Water.empty() || !s_Data->Shader || !s_Data->QuadVertexArray)
				return;

			s_Data->Shader->Bind();
			s_Data->Shader->SetMat4("u_ViewProjection", viewProjection);
			s_Data->Shader->SetFloat3("u_CameraPosition", cameraPosition);
			s_Data->Shader->SetFloat("u_MoveFactor", std::fmod(timeSeconds * 0.05f, 1.0f));
			s_Data->Shader->SetFloat("u_NearClip", glm::max(nearClip, 0.001f));
			s_Data->Shader->SetFloat("u_FarClip", glm::max(farClip, nearClip + 0.001f));

			glm::vec3 lightDirection = { -0.35f, -1.0f, -0.15f };
			glm::vec4 lightColor = { 1.0f, 0.98f, 0.92f, 1.0f };
			float lightIntensity = 1.0f;
			if (!frameData.DirectionalLights.empty())
			{
				lightDirection = frameData.DirectionalLights.front().Direction;
				lightColor = frameData.DirectionalLights.front().Color;
				lightIntensity = frameData.DirectionalLights.front().Intensity;
			}

			s_Data->Shader->SetFloat3("u_LightDirection", lightDirection);
			s_Data->Shader->SetFloat4("u_LightColor", lightColor);
			s_Data->Shader->SetFloat("u_LightIntensity", lightIntensity);
			s_Data->Shader->SetInt("u_ReflectionTexture", kReflectionTextureSlot);
			s_Data->Shader->SetInt("u_RefractionTexture", kRefractionTextureSlot);
			s_Data->Shader->SetInt("u_DudvMap", kDudvTextureSlot);
			s_Data->Shader->SetInt("u_NormalMap", kNormalTextureSlot);
			s_Data->Shader->SetInt("u_RefractionDepthTexture", kRefractionDepthTextureSlot);

			glActiveTexture(GL_TEXTURE0 + kReflectionTextureSlot);
			glBindTexture(GL_TEXTURE_2D, s_Data->ReflectionTextureRendererID);
			glActiveTexture(GL_TEXTURE0 + kRefractionTextureSlot);
			glBindTexture(GL_TEXTURE_2D, s_Data->RefractionTextureRendererID);
			glActiveTexture(GL_TEXTURE0 + kRefractionDepthTextureSlot);
			glBindTexture(GL_TEXTURE_2D, s_Data->RefractionDepthTextureRendererID);

			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

			s_Data->QuadVertexArray->Bind();
			for (const auto& water : frameData.Water)
			{
				Ref<Texture2D> dudvTexture = ResolveWaterTexture(water.DUDVMapAsset, s_Data->DudvTexture);
				Ref<Texture2D> normalTexture = ResolveWaterTexture(water.NormalMapAsset, s_Data->NormalTexture);
				dudvTexture->Bind(kDudvTextureSlot);
				normalTexture->Bind(kNormalTextureSlot);

				glm::mat4 transform = water.Transform
					* glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, water.Height, 0.0f))
					* glm::scale(glm::mat4(1.0f), glm::vec3(water.Size.x, 1.0f, water.Size.y));

				s_Data->Shader->SetMat4("u_Transform", transform);
				s_Data->Shader->SetFloat4("u_ShallowColor", water.ShallowColor);
				s_Data->Shader->SetFloat4("u_DeepColor", water.DeepColor);
				s_Data->Shader->SetFloat("u_WaveStrength", water.WaveStrength);
				s_Data->Shader->SetFloat("u_Reflectivity", water.Reflectivity);
				s_Data->Shader->SetFloat("u_FresnelPower", water.FresnelPower);
				RenderCommand::DrawIndexed(s_Data->QuadVertexArray);
			}

			glDisable(GL_BLEND);
		}
	}

	void WaterRenderer::Init()
	{
		if (s_Initialized)
			return;

		s_Data = new WaterRendererData();
		s_Data->Shader = Shader::Create("WaterRenderer_Main", kWaterVertex, kWaterFragment);
		s_Data->DudvTexture = BuildGeneratedTexture(false);
		s_Data->NormalTexture = BuildGeneratedTexture(true);
		BuildWaterQuad();
		ResizeFramebufferSet(640, 360, 1280, 720);
		s_Initialized = true;
	}

	void WaterRenderer::Shutdown()
	{
		if (!s_Data)
			return;

		DestroyFramebuffer(s_Data->ReflectionFramebufferRendererID, s_Data->ReflectionTextureRendererID, s_Data->ReflectionDepthBufferRendererID, false);
		DestroyFramebuffer(s_Data->RefractionFramebufferRendererID, s_Data->RefractionTextureRendererID, s_Data->RefractionDepthTextureRendererID, true);
		delete s_Data;
		s_Data = nullptr;
		s_Initialized = false;
	}

	WaterRenderTargetState WaterRenderer::BuildRenderTargets(const Scene3DFrameData& frameData, uint32_t viewportWidth, uint32_t viewportHeight)
	{
		WaterRenderTargetState state;
		if (!s_Initialized || frameData.Water.empty() || viewportWidth == 0 || viewportHeight == 0)
			return state;

		const uint32_t reflectionWidth = glm::max(viewportWidth / 2, 320u);
		const uint32_t reflectionHeight = glm::max(viewportHeight / 2, 180u);
		const uint32_t refractionWidth = glm::max(viewportWidth, 320u);
		const uint32_t refractionHeight = glm::max(viewportHeight, 180u);
		ResizeFramebufferSet(reflectionWidth, reflectionHeight, refractionWidth, refractionHeight);

		state.Active = true;
		state.WaterHeight = frameData.Water.front().Transform[3].y + frameData.Water.front().Height;
		state.ReflectionTextureRendererID = s_Data->ReflectionTextureRendererID;
		state.RefractionTextureRendererID = s_Data->RefractionTextureRendererID;
		state.RefractionDepthTextureRendererID = s_Data->RefractionDepthTextureRendererID;
		state.ReflectionClipPlane = { 0.0f, 1.0f, 0.0f, -state.WaterHeight };
		state.RefractionClipPlane = { 0.0f, -1.0f, 0.0f, state.WaterHeight };
		return state;
	}

	bool WaterRenderer::BeginReflectionPass(const WaterRenderTargetState& state)
	{
		if (!s_Initialized || !state.Active || !s_Data || s_Data->ReflectionFramebufferRendererID == 0)
			return false;

		BeginOffscreenPass(s_Data->ReflectionFramebufferRendererID, s_Data->ReflectionWidth, s_Data->ReflectionHeight);
		return true;
	}

	bool WaterRenderer::BeginRefractionPass(const WaterRenderTargetState& state)
	{
		if (!s_Initialized || !state.Active || !s_Data || s_Data->RefractionFramebufferRendererID == 0)
			return false;

		BeginOffscreenPass(s_Data->RefractionFramebufferRendererID, s_Data->RefractionWidth, s_Data->RefractionHeight);
		return true;
	}

	void WaterRenderer::EndWaterPass()
	{
		if (!s_Data || !s_Data->OffscreenPassActive)
			return;

		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(s_Data->PreviousFramebuffer));
		glViewport(s_Data->PreviousViewport[0], s_Data->PreviousViewport[1], s_Data->PreviousViewport[2], s_Data->PreviousViewport[3]);
		s_Data->OffscreenPassActive = false;
	}

	void WaterRenderer::Render(const EditorCamera& camera, const Scene3DFrameData& frameData, float timeSeconds)
	{
		Render(camera.GetViewProjection(), camera.GetPosition(), camera.GetNearClip(), camera.GetFarClip(), frameData, timeSeconds);
	}

	void WaterRenderer::Render(const Camera& camera, const glm::mat4& transform, const Scene3DFrameData& frameData, float timeSeconds)
	{
		const SceneCamera* sceneCamera = dynamic_cast<const SceneCamera*>(&camera);
		const float nearClip = sceneCamera ? sceneCamera->GetPerspectiveNearClip() : 0.1f;
		const float farClip = sceneCamera ? sceneCamera->GetPerspectiveFarClip() : 1000.0f;
		Render(camera.GetProjection() * glm::inverse(transform), glm::vec3(transform[3]), nearClip, farClip, frameData, timeSeconds);
	}

	void WaterRenderer::Render(const glm::mat4& viewProjection, const glm::vec3& cameraPosition, float nearClip, float farClip, const Scene3DFrameData& frameData, float timeSeconds)
	{
		RenderWaterSurfaceInternal(viewProjection, cameraPosition, nearClip, farClip, frameData, timeSeconds);
	}
}
