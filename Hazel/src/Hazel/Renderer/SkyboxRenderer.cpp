#include "hzpch.h"
#include "SkyboxRenderer.h"

#include "Hazel/Renderer/Buffer.h"
#include "Hazel/Renderer/RenderCommand.h"
#include "Hazel/Renderer/Shader.h"
#include "Hazel/Renderer/VertexArray.h"

#include <glad/glad.h>

namespace Hazel
{
	namespace
	{
		struct SkyboxRendererData
		{
			Ref<VertexArray> CubeVA;
			Ref<Shader> Shader;
			glm::mat4 ViewProjection = glm::mat4(1.0f);
			bool SceneActive = false;
		};

		SkyboxRendererData* s_Data = nullptr;

		constexpr float kSkyboxCubeVertices[] = {
			-1.0f, -1.0f, -1.0f,
			 1.0f, -1.0f, -1.0f,
			 1.0f,  1.0f, -1.0f,
			-1.0f,  1.0f, -1.0f,
			-1.0f, -1.0f,  1.0f,
			 1.0f, -1.0f,  1.0f,
			 1.0f,  1.0f,  1.0f,
			-1.0f,  1.0f,  1.0f
		};

		constexpr uint32_t kSkyboxCubeIndices[] = {
			0, 1, 2, 2, 3, 0,
			1, 5, 6, 6, 2, 1,
			5, 4, 7, 7, 6, 5,
			4, 0, 3, 3, 7, 4,
			3, 2, 6, 6, 7, 3,
			4, 5, 1, 1, 0, 4
		};

		constexpr const char* kSkyboxVertexSource = R"(
#version 450 core
layout(location = 0) in vec3 a_Position;

uniform mat4 u_ViewProjection;
uniform float u_Rotation;

out vec3 v_Direction;

void main()
{
    mat2 rotation = mat2(cos(u_Rotation), -sin(u_Rotation), sin(u_Rotation), cos(u_Rotation));
    vec3 rotated = vec3(rotation * a_Position.xz, a_Position.y).xzy;
    v_Direction = rotated;
    vec4 position = u_ViewProjection * vec4(rotated * 64.0, 1.0);
    gl_Position = position.xyww;
}
)";

		constexpr const char* kSkyboxFragmentSource = R"(
#version 450 core
layout(location = 0) out vec4 color;

in vec3 v_Direction;

uniform float u_Exposure;
uniform vec3 u_ZenithColor;
uniform vec3 u_HorizonColor;
uniform vec3 u_GroundColor;
uniform vec3 u_FogColor;
uniform float u_DayNightBlend;

void main()
{
    vec3 dir = normalize(v_Direction);
    float upAmount = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 upper = mix(u_HorizonColor, u_ZenithColor, smoothstep(0.35, 1.0, upAmount));
    vec3 lower = mix(u_GroundColor, u_HorizonColor, smoothstep(0.0, 0.52, upAmount));
    vec3 sky = mix(lower, upper, smoothstep(0.2, 0.8, upAmount));
    vec3 nightTint = mix(sky * vec3(0.18, 0.22, 0.35), u_FogColor * 0.6, 0.35);
    sky = mix(sky, nightTint, clamp(u_DayNightBlend, 0.0, 1.0));
    sky *= max(u_Exposure, 0.0);
    color = vec4(clamp(sky, 0.0, 1.0), 1.0);
}
)";

		glm::mat4 BuildRotationOnlyViewProjection(const glm::mat4& projection, const glm::mat4& view)
		{
			glm::mat4 rotationOnlyView = glm::mat4(glm::mat3(view));
			return projection * rotationOnlyView;
		}
	}

	void SkyboxRenderer::Init()
	{
		if (s_Data)
			return;

		s_Data = new SkyboxRendererData();
		s_Data->Shader = Shader::Create("SkyboxRenderer", kSkyboxVertexSource, kSkyboxFragmentSource);

		s_Data->CubeVA = VertexArray::Create();
		auto vertexBuffer = VertexBuffer::Create(const_cast<float*>(kSkyboxCubeVertices), sizeof(kSkyboxCubeVertices));
		vertexBuffer->SetLayout({
			{ ShaderDataType::Float3, "a_Position" }
		});
		s_Data->CubeVA->AddVertexBuffer(vertexBuffer);
		auto indexBuffer = IndexBuffer::Create(const_cast<uint32_t*>(kSkyboxCubeIndices), static_cast<uint32_t>(sizeof(kSkyboxCubeIndices) / sizeof(uint32_t)));
		s_Data->CubeVA->SetIndexBuffer(indexBuffer);
	}

	void SkyboxRenderer::Shutdown()
	{
		delete s_Data;
		s_Data = nullptr;
	}

	void SkyboxRenderer::BeginScene(const EditorCamera& camera)
	{
		if (!s_Data)
			Init();

		s_Data->SceneActive = true;
		s_Data->ViewProjection = BuildRotationOnlyViewProjection(camera.GetProjection(), camera.GetViewMatrix());
	}

	void SkyboxRenderer::BeginScene(const Camera& camera, const glm::mat4& transform)
	{
		if (!s_Data)
			Init();

		s_Data->SceneActive = true;
		const glm::mat4 view = glm::inverse(transform);
		s_Data->ViewProjection = BuildRotationOnlyViewProjection(camera.GetProjection(), view);
	}

	void SkyboxRenderer::BeginScene(const glm::mat4& projection, const glm::mat4& view)
	{
		if (!s_Data)
			Init();

		s_Data->SceneActive = true;
		s_Data->ViewProjection = BuildRotationOnlyViewProjection(projection, view);
	}

	void SkyboxRenderer::EndScene()
	{
		if (s_Data)
			s_Data->SceneActive = false;
	}

	void SkyboxRenderer::Submit(const SkyboxRenderData& data)
	{
		if (!s_Data || !s_Data->SceneActive)
			return;

		glDepthFunc(GL_LEQUAL);
		glDepthMask(GL_FALSE);

		s_Data->Shader->Bind();
		s_Data->Shader->SetMat4("u_ViewProjection", s_Data->ViewProjection);
		s_Data->Shader->SetFloat("u_Exposure", data.Exposure);
		s_Data->Shader->SetFloat("u_Rotation", data.Rotation);
		s_Data->Shader->SetFloat("u_DayNightBlend", data.DayNightBlend);
		s_Data->Shader->SetFloat3("u_ZenithColor", data.ZenithColor);
		s_Data->Shader->SetFloat3("u_HorizonColor", data.HorizonColor);
		s_Data->Shader->SetFloat3("u_GroundColor", data.GroundColor);
		s_Data->Shader->SetFloat3("u_FogColor", data.FogColor);

		RenderCommand::DrawIndexed(s_Data->CubeVA);

		glDepthMask(GL_TRUE);
		glDepthFunc(GL_LESS);
	}
}
