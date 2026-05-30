#include "hzpch.h"
#include "Renderer3D.h"

#include "Hazel/Renderer/RenderCommand.h"
#include "Hazel/Renderer/Shader.h"

namespace Hazel
{
	namespace
	{
		struct Renderer3DData
		{
			std::shared_ptr<Shader> Shader;
			glm::mat4 ViewProjection = glm::mat4(1.0f);
			glm::vec3 CameraPosition = glm::vec3(0.0f);
			bool SceneActive = false;
			DirectionalLightRenderData DirectionalLight;
			bool HasDirectionalLight = false;
			std::vector<PointLightRenderData> PointLights;
		};

		Renderer3DData* s_Data = nullptr;

		constexpr const char* kForwardLitVertex = R"(
#version 450 core
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;

uniform mat4 u_ViewProjection;
uniform mat4 u_Transform;

out vec3 v_WorldPosition;
out vec3 v_Normal;
out vec2 v_TexCoord;

void main()
{
    vec4 worldPosition = u_Transform * vec4(a_Position, 1.0);
    v_WorldPosition = worldPosition.xyz;
    v_Normal = normalize(mat3(transpose(inverse(u_Transform))) * a_Normal);
    v_TexCoord = a_TexCoord;
    gl_Position = u_ViewProjection * worldPosition;
}
)";

		constexpr const char* kForwardLitFragment = R"(
#version 450 core
layout(location = 0) out vec4 color;

in vec3 v_WorldPosition;
in vec3 v_Normal;
in vec2 v_TexCoord;

uniform vec4 u_AlbedoColor;
uniform bool u_UseTexture;
uniform sampler2D u_AlbedoTexture;
uniform float u_ShineDamper;
uniform float u_Reflectivity;
uniform vec3 u_CameraPosition;

uniform bool u_HasDirectionalLight;
uniform vec3 u_DirectionalLightDirection;
uniform vec4 u_DirectionalLightColor;
uniform float u_DirectionalLightIntensity;

uniform int u_PointLightCount;
uniform vec3 u_PointLightPositions[4];
uniform vec4 u_PointLightColors[4];
uniform vec2 u_PointLightIntensityRange[4];

void main()
{
    vec4 albedo = u_UseTexture ? texture(u_AlbedoTexture, v_TexCoord) * u_AlbedoColor : u_AlbedoColor;
    vec3 normal = normalize(v_Normal);
    vec3 viewDir = normalize(u_CameraPosition - v_WorldPosition);

    vec3 ambient = 0.16 * albedo.rgb;
    vec3 lighting = ambient;

    if (u_HasDirectionalLight)
    {
        vec3 lightDir = normalize(-u_DirectionalLightDirection);
        float diffuse = max(dot(normal, lightDir), 0.0);
        vec3 halfwayDir = normalize(lightDir + viewDir);
        float specular = pow(max(dot(normal, halfwayDir), 0.0), max(u_ShineDamper, 1.0)) * u_Reflectivity;
        lighting += (albedo.rgb * diffuse + specular) * u_DirectionalLightColor.rgb * u_DirectionalLightIntensity;
    }

    for (int i = 0; i < u_PointLightCount; i++)
    {
        vec3 lightVector = u_PointLightPositions[i] - v_WorldPosition;
        float distanceToLight = length(lightVector);
        vec3 lightDir = distanceToLight > 0.0001 ? normalize(lightVector) : vec3(0.0, 1.0, 0.0);
        float attenuation = clamp(1.0 - distanceToLight / max(u_PointLightIntensityRange[i].y, 0.001), 0.0, 1.0);
        float diffuse = max(dot(normal, lightDir), 0.0);
        vec3 halfwayDir = normalize(lightDir + viewDir);
        float specular = pow(max(dot(normal, halfwayDir), 0.0), max(u_ShineDamper, 1.0)) * u_Reflectivity;
        lighting += (albedo.rgb * diffuse + specular) * u_PointLightColors[i].rgb * u_PointLightIntensityRange[i].x * attenuation;
    }

    color = vec4(clamp(lighting, 0.0, 1.0), albedo.a);
}
)";
	}

	void Renderer3D::Init()
	{
		if (s_Data)
			return;

		s_Data = new Renderer3DData();
		s_Data->Shader = Shader::Create("Renderer3D_ForwardLit", kForwardLitVertex, kForwardLitFragment);
		s_Data->Shader->Bind();
		s_Data->Shader->SetInt("u_AlbedoTexture", 0);
	}

	void Renderer3D::Shutdown()
	{
		delete s_Data;
		s_Data = nullptr;
	}

	void Renderer3D::BeginScene(const EditorCamera& camera)
	{
		if (!s_Data)
			Init();

		s_Data->SceneActive = true;
		s_Data->ViewProjection = camera.GetViewProjection();
		s_Data->CameraPosition = camera.GetPosition();
		s_Data->HasDirectionalLight = false;
		s_Data->PointLights.clear();
	}

	void Renderer3D::BeginScene(const Camera& camera, const glm::mat4& transform)
	{
		if (!s_Data)
			Init();

		s_Data->SceneActive = true;
		s_Data->ViewProjection = camera.GetProjection() * glm::inverse(transform);
		s_Data->CameraPosition = glm::vec3(transform[3]);
		s_Data->HasDirectionalLight = false;
		s_Data->PointLights.clear();
	}

	void Renderer3D::EndScene()
	{
		if (s_Data)
			s_Data->SceneActive = false;
	}

	void Renderer3D::SetDirectionalLight(const DirectionalLightRenderData* light)
	{
		if (!s_Data)
			Init();

		if (light)
		{
			s_Data->DirectionalLight = *light;
			s_Data->HasDirectionalLight = true;
		}
		else
		{
			s_Data->HasDirectionalLight = false;
		}
	}

	void Renderer3D::SetPointLights(const std::vector<PointLightRenderData>& lights)
	{
		if (!s_Data)
			Init();

		s_Data->PointLights = lights;
		if (s_Data->PointLights.size() > 4)
			s_Data->PointLights.resize(4);
	}

	void Renderer3D::SubmitMesh(const std::shared_ptr<Mesh>& mesh, const MeshMaterial& material, const glm::mat4& transform)
	{
		if (!s_Data || !s_Data->SceneActive || !mesh || !mesh->IsValid())
			return;

		s_Data->Shader->Bind();
		s_Data->Shader->SetMat4("u_ViewProjection", s_Data->ViewProjection);
		s_Data->Shader->SetMat4("u_Transform", transform);
		s_Data->Shader->SetFloat4("u_AlbedoColor", material.AlbedoColor);
		s_Data->Shader->SetFloat("u_ShineDamper", material.ShineDamper);
		s_Data->Shader->SetFloat("u_Reflectivity", material.Reflectivity);
		s_Data->Shader->SetFloat3("u_CameraPosition", s_Data->CameraPosition);
		s_Data->Shader->SetInt("u_UseTexture", material.UseTexture ? 1 : 0);

		s_Data->Shader->SetInt("u_HasDirectionalLight", s_Data->HasDirectionalLight ? 1 : 0);
		if (s_Data->HasDirectionalLight)
		{
			s_Data->Shader->SetFloat3("u_DirectionalLightDirection", s_Data->DirectionalLight.Direction);
			s_Data->Shader->SetFloat4("u_DirectionalLightColor", s_Data->DirectionalLight.Color);
			s_Data->Shader->SetFloat("u_DirectionalLightIntensity", s_Data->DirectionalLight.Intensity);
		}
		else
		{
			s_Data->Shader->SetFloat3("u_DirectionalLightDirection", glm::vec3(0.0f, -1.0f, 0.0f));
			s_Data->Shader->SetFloat4("u_DirectionalLightColor", glm::vec4(0.0f));
			s_Data->Shader->SetFloat("u_DirectionalLightIntensity", 0.0f);
		}

		s_Data->Shader->SetInt("u_PointLightCount", static_cast<int>(s_Data->PointLights.size()));
		for (size_t index = 0; index < 4; index++)
		{
			const std::string positionUniform = "u_PointLightPositions[" + std::to_string(index) + "]";
			const std::string colorUniform = "u_PointLightColors[" + std::to_string(index) + "]";
			const std::string infoUniform = "u_PointLightIntensityRange[" + std::to_string(index) + "]";
			if (index < s_Data->PointLights.size())
			{
				const auto& pointLight = s_Data->PointLights[index];
				s_Data->Shader->SetFloat3(positionUniform, pointLight.Position);
				s_Data->Shader->SetFloat4(colorUniform, pointLight.Color);
				s_Data->Shader->SetFloat2(infoUniform, { pointLight.Intensity, pointLight.Range });
			}
			else
			{
				s_Data->Shader->SetFloat3(positionUniform, glm::vec3(0.0f));
				s_Data->Shader->SetFloat4(colorUniform, glm::vec4(0.0f));
				s_Data->Shader->SetFloat2(infoUniform, glm::vec2(0.0f));
			}
		}

		if (material.UseTexture && material.AlbedoTexture)
			material.AlbedoTexture->Bind(0);

		auto vertexArray = mesh->GetVertexArray();
		vertexArray->Bind();
		RenderCommand::DrawIndexed(vertexArray, mesh->GetIndexCount());
	}
}
