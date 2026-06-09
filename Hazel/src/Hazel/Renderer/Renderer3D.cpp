#include "hzpch.h"
#include "Renderer3D.h"

#include "Hazel/Renderer/RenderCommand.h"
#include "Hazel/Renderer/Shader.h"

#include <glad/glad.h>

namespace Hazel
{
	namespace
	{
		constexpr uint32_t kShadowMapTextureSlot = 5;
		constexpr uint32_t kNormalTextureSlot = 1;
		constexpr uint32_t kSpecularTextureSlot = 2;

		struct Renderer3DData
		{
			std::shared_ptr<Shader> Shader;
			glm::mat4 ViewProjection = glm::mat4(1.0f);
			glm::vec3 CameraPosition = glm::vec3(0.0f);
			bool SceneActive = false;
			glm::vec4 ClipPlane = glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f);
			glm::vec4 FogColor = glm::vec4(0.0f);
			float FogDensity = 0.0f;
			float FogGradient = 1.0f;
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
layout(location = 3) in vec3 a_Tangent;

uniform mat4 u_ViewProjection;
uniform mat4 u_Transform;
uniform mat4 u_DirectionalLightSpaceMatrix;

out vec3 v_WorldPosition;
out vec3 v_Normal;
out vec2 v_TexCoord;
out vec4 v_LightSpacePosition;
out mat3 v_TBN;

void main()
{
    vec4 worldPosition = u_Transform * vec4(a_Position, 1.0);
    mat3 normalMatrix = mat3(transpose(inverse(u_Transform)));
    vec3 worldNormal = normalize(normalMatrix * a_Normal);
    vec3 worldTangent = normalize(mat3(u_Transform) * a_Tangent);
    worldTangent = normalize(worldTangent - dot(worldTangent, worldNormal) * worldNormal);
    vec3 worldBitangent = normalize(cross(worldNormal, worldTangent));
    v_WorldPosition = worldPosition.xyz;
    v_Normal = worldNormal;
    v_TexCoord = a_TexCoord;
    v_LightSpacePosition = u_DirectionalLightSpaceMatrix * worldPosition;
    v_TBN = mat3(worldTangent, worldBitangent, worldNormal);
    gl_Position = u_ViewProjection * worldPosition;
}
)";

		constexpr const char* kForwardLitFragment = R"(
#version 450 core
layout(location = 0) out vec4 color;

in vec3 v_WorldPosition;
in vec3 v_Normal;
in vec2 v_TexCoord;
in vec4 v_LightSpacePosition;

uniform vec4 u_AlbedoColor;
uniform bool u_UseTexture;
uniform sampler2D u_AlbedoTexture;
uniform bool u_UseNormalMap;
uniform sampler2D u_NormalTexture;
uniform bool u_UseSpecularMap;
uniform sampler2D u_SpecularTexture;
uniform float u_ShineDamper;
uniform float u_Reflectivity;
uniform float u_EnvironmentStrength;
uniform vec3 u_CameraPosition;
uniform vec4 u_ClipPlane;
uniform vec4 u_FogColor;
uniform float u_FogDensity;
uniform float u_FogGradient;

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

uniform int u_PointLightCount;
uniform vec3 u_PointLightPositions[4];
uniform vec4 u_PointLightColors[4];
uniform vec2 u_PointLightIntensityRange[4];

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

    vec4 albedo = u_UseTexture ? texture(u_AlbedoTexture, v_TexCoord) * u_AlbedoColor : u_AlbedoColor;
    vec3 tangentNormal = texture(u_NormalTexture, v_TexCoord).rgb * 2.0 - 1.0;
    vec3 normal = u_UseNormalMap ? normalize(v_TBN * tangentNormal) : normalize(v_Normal);
    vec3 viewDir = normalize(u_CameraPosition - v_WorldPosition);
    float specularSample = u_UseSpecularMap ? dot(texture(u_SpecularTexture, v_TexCoord).rgb, vec3(0.33333334)) : 1.0;

    vec3 ambient = 0.16 * albedo.rgb;
    vec3 lighting = ambient;

    if (u_HasDirectionalLight)
    {
        vec3 lightDir = normalize(-u_DirectionalLightDirection);
        float diffuse = max(dot(normal, lightDir), 0.0);
        vec3 halfwayDir = normalize(lightDir + viewDir);
        float specular = pow(max(dot(normal, halfwayDir), 0.0), max(u_ShineDamper, 1.0)) * u_Reflectivity * specularSample;
        float shadowFactor = ComputeDirectionalShadow(normal, lightDir) * clamp(u_DirectionalShadowStrength, 0.0, 1.0);
        lighting += (albedo.rgb * diffuse + specular) * u_DirectionalLightColor.rgb * u_DirectionalLightIntensity * (1.0 - shadowFactor);
    }

    for (int i = 0; i < u_PointLightCount; i++)
    {
        vec3 lightVector = u_PointLightPositions[i] - v_WorldPosition;
        float distanceToLight = length(lightVector);
        vec3 lightDir = distanceToLight > 0.0001 ? normalize(lightVector) : vec3(0.0, 1.0, 0.0);
        float attenuation = clamp(1.0 - distanceToLight / max(u_PointLightIntensityRange[i].y, 0.001), 0.0, 1.0);
        float diffuse = max(dot(normal, lightDir), 0.0);
        vec3 halfwayDir = normalize(lightDir + viewDir);
        float specular = pow(max(dot(normal, halfwayDir), 0.0), max(u_ShineDamper, 1.0)) * u_Reflectivity * specularSample;
        lighting += (albedo.rgb * diffuse + specular) * u_PointLightColors[i].rgb * u_PointLightIntensityRange[i].x * attenuation;
    }

    float viewDistance = length(u_CameraPosition - v_WorldPosition);
    float fogFactor = exp(-pow(viewDistance * max(u_FogDensity, 0.0), max(u_FogGradient, 0.0001)));
    fogFactor = clamp(fogFactor, 0.0, 1.0);
    vec3 litColor = clamp(lighting, 0.0, 1.0);
    vec3 finalColor = mix(u_FogColor.rgb, litColor, fogFactor);
    color = vec4(finalColor, albedo.a);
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
		s_Data->Shader->SetInt("u_NormalTexture", kNormalTextureSlot);
		s_Data->Shader->SetInt("u_SpecularTexture", kSpecularTextureSlot);
		s_Data->Shader->SetInt("u_DirectionalShadowMap", kShadowMapTextureSlot);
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
		s_Data->ClipPlane = glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f);
		s_Data->FogColor = glm::vec4(0.0f);
		s_Data->FogDensity = 0.0f;
		s_Data->FogGradient = 1.0f;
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
		s_Data->ClipPlane = glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f);
		s_Data->FogColor = glm::vec4(0.0f);
		s_Data->FogDensity = 0.0f;
		s_Data->FogGradient = 1.0f;
		s_Data->HasDirectionalLight = false;
		s_Data->PointLights.clear();
	}

	void Renderer3D::BeginScene(const glm::mat4& viewProjection, const glm::vec3& cameraPosition)
	{
		if (!s_Data)
			Init();

		s_Data->SceneActive = true;
		s_Data->ViewProjection = viewProjection;
		s_Data->CameraPosition = cameraPosition;
		s_Data->ClipPlane = glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f);
		s_Data->FogColor = glm::vec4(0.0f);
		s_Data->FogDensity = 0.0f;
		s_Data->FogGradient = 1.0f;
		s_Data->HasDirectionalLight = false;
		s_Data->PointLights.clear();
	}

	void Renderer3D::SetClipPlane(const glm::vec4& clipPlane)
	{
		if (!s_Data)
			Init();

		s_Data->ClipPlane = clipPlane;
	}

	void Renderer3D::ClearClipPlane()
	{
		SetClipPlane(glm::vec4(0.0f, 0.0f, 0.0f, 100000.0f));
	}

	void Renderer3D::SetFog(const glm::vec4& color, float density, float gradient)
	{
		if (!s_Data)
			Init();

		s_Data->FogColor = color;
		s_Data->FogDensity = density;
		s_Data->FogGradient = gradient;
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
		s_Data->Shader->SetInt("u_UseNormalMap", material.UseNormalMap && material.NormalTexture ? 1 : 0);
		s_Data->Shader->SetInt("u_UseSpecularMap", material.UseSpecularMap && material.SpecularTexture ? 1 : 0);

		s_Data->Shader->SetInt("u_HasDirectionalLight", s_Data->HasDirectionalLight ? 1 : 0);
		if (s_Data->HasDirectionalLight)
		{
			s_Data->Shader->SetFloat3("u_DirectionalLightDirection", s_Data->DirectionalLight.Direction);
			s_Data->Shader->SetFloat4("u_DirectionalLightColor", s_Data->DirectionalLight.Color);
			s_Data->Shader->SetFloat("u_DirectionalLightIntensity", s_Data->DirectionalLight.Intensity);
			s_Data->Shader->SetFloat("u_DirectionalShadowStrength", s_Data->DirectionalLight.ShadowStrength);
			s_Data->Shader->SetMat4("u_DirectionalLightSpaceMatrix", s_Data->DirectionalLight.LightSpaceMatrix);
			s_Data->Shader->SetFloat("u_DirectionalShadowBias", s_Data->DirectionalLight.ShadowBias);
			s_Data->Shader->SetFloat("u_DirectionalShadowNormalBias", s_Data->DirectionalLight.ShadowNormalBias);
			s_Data->Shader->SetFloat("u_DirectionalShadowSoftness", s_Data->DirectionalLight.ShadowSoftness);
			s_Data->Shader->SetInt("u_DirectionalShadowPCFRadius", glm::clamp(s_Data->DirectionalLight.ShadowPCFSamples / 2, 0, 4));
			if (s_Data->DirectionalLight.ShadowMapRendererID != 0 && s_Data->DirectionalLight.ShadowMapResolution > 0)
			{
				glActiveTexture(GL_TEXTURE0 + kShadowMapTextureSlot);
				glBindTexture(GL_TEXTURE_2D, s_Data->DirectionalLight.ShadowMapRendererID);
				s_Data->Shader->SetInt("u_DirectionalShadowsEnabled", 1);
				const float texelSize = 1.0f / static_cast<float>(s_Data->DirectionalLight.ShadowMapResolution);
				s_Data->Shader->SetFloat2("u_DirectionalShadowTexelSize", { texelSize, texelSize });
			}
			else
			{
				s_Data->Shader->SetInt("u_DirectionalShadowsEnabled", 0);
				s_Data->Shader->SetFloat2("u_DirectionalShadowTexelSize", { 0.0f, 0.0f });
			}
		}
		else
		{
			s_Data->Shader->SetFloat3("u_DirectionalLightDirection", glm::vec3(0.0f, -1.0f, 0.0f));
			s_Data->Shader->SetFloat4("u_DirectionalLightColor", glm::vec4(0.0f));
			s_Data->Shader->SetFloat("u_DirectionalLightIntensity", 0.0f);
			s_Data->Shader->SetFloat("u_DirectionalShadowStrength", 0.0f);
			s_Data->Shader->SetMat4("u_DirectionalLightSpaceMatrix", glm::mat4(1.0f));
			s_Data->Shader->SetFloat("u_DirectionalShadowBias", 0.0f);
			s_Data->Shader->SetFloat("u_DirectionalShadowNormalBias", 0.0f);
			s_Data->Shader->SetFloat("u_DirectionalShadowSoftness", 0.0f);
			s_Data->Shader->SetInt("u_DirectionalShadowPCFRadius", 0);
			s_Data->Shader->SetInt("u_DirectionalShadowsEnabled", 0);
			s_Data->Shader->SetFloat2("u_DirectionalShadowTexelSize", { 0.0f, 0.0f });
		}

		s_Data->Shader->SetFloat("u_EnvironmentStrength", material.EnvironmentStrength);
		s_Data->Shader->SetFloat4("u_ClipPlane", s_Data->ClipPlane);
		s_Data->Shader->SetFloat4("u_FogColor", s_Data->FogColor);
		s_Data->Shader->SetFloat("u_FogDensity", s_Data->FogDensity);
		s_Data->Shader->SetFloat("u_FogGradient", s_Data->FogGradient);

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
		if (material.UseNormalMap && material.NormalTexture)
			material.NormalTexture->Bind(kNormalTextureSlot);
		if (material.UseSpecularMap && material.SpecularTexture)
			material.SpecularTexture->Bind(kSpecularTextureSlot);

		auto vertexArray = mesh->GetVertexArray();
		vertexArray->Bind();
		RenderCommand::DrawIndexed(vertexArray, mesh->GetIndexCount());
	}
}
