#include "hzpch.h"
#include "Hazel/Renderer/Renderer.h"
#include "Hazel/Renderer/ParticleRenderer.h"
#include "Hazel/Renderer/PostProcessRenderer.h"
#include "Hazel/Renderer/Renderer2D.h"
#include "Hazel/Renderer/Renderer3D.h"
#include "Hazel/Renderer/ShadowRenderer.h"
#include "Hazel/Renderer/SkyboxRenderer.h"
#include "Hazel/Renderer/TerrainRenderer.h"
#include "Hazel/Renderer/WaterRenderer.h"

namespace Hazel {

	Scope<Renderer::SceneData> Renderer::s_SceneData = CreateScope<Renderer::SceneData>();

	void Renderer::Init()
	{
		HZ_PROFILE_FUNCTION();

		RenderCommand::Init();
		Renderer2D::Init();
		Renderer3D::Init();
		SkyboxRenderer::Init();
		ShadowRenderer::Init();
		WaterRenderer::Init();
		TerrainRenderer::Init();
		ParticleRenderer::Init();
		PostProcessRenderer::Init();
	}

	void Renderer::Shutdown()
	{
		PostProcessRenderer::Shutdown();
		ParticleRenderer::Shutdown();
		TerrainRenderer::Shutdown();
		WaterRenderer::Shutdown();
		ShadowRenderer::Shutdown();
		SkyboxRenderer::Shutdown();
		Renderer3D::Shutdown();
		Renderer2D::Shutdown();
	}

	void Renderer::OnWindowResize(uint32_t width, uint32_t height)
	{
		RenderCommand::SetViewport(0, 0, width, height);
	}

	void Renderer::BeginScene(OrthographicCamera& camera)
	{
		s_SceneData->ViewProjectionMatrix = camera.GetViewProjectionMatrix();
	}

	void Renderer::EndScene()
	{
	}

	void Renderer::Submit(const Ref<Shader>& shader, const Ref<VertexArray>& vertexArray, const glm::mat4& transform)
	{
		shader->Bind();
		shader->SetMat4("u_ViewProjection", s_SceneData->ViewProjectionMatrix);
		shader->SetMat4("u_Transform", transform);

		vertexArray->Bind();
		RenderCommand::DrawIndexed(vertexArray);
	}

}
