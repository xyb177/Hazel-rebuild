#include "EditorLayer.h"
#include <imgui/imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Platform/OpenGL/OpenGLShader.h"
#include "Hazel/Renderer/Shader.h"
#include <chrono>
#include <fstream>
#include <functional>
#include <cstdint>
#include <system_error>
#include "Hazel/Scene/SceneSerializer.h"
#include "Hazel/Utils/PlatformUtils.h"
#include "Hazel/Project/Project.h"
#include "Hazel/Scripting/ScriptEngine.h"
#include "Hazel/Core/KeyCodes.h"
#include "Hazel/Core/MouseCodes.h"
#include "Hazel/Renderer/SceneRenderFeatureDriver.h"
#include "Hazel/Renderer/SceneRenderExtensions.h"
#include "Hazel/Renderer/PostProcessRenderer.h"
#include "Hazel/Renderer/ParticleRenderer.h"
#include "Hazel/Renderer/ShadowRenderer.h"
#include "Hazel/Renderer/TerrainRenderer.h"

#include "ImGuizmo.h"
#include <imgui/imgui_internal.h>
#include "Hazel/Math/Math.h"
namespace Hazel
{
	#define HZ_KEY_LEFT_CONTROL Hazel::Key::LeftControl
	#define HZ_KEY_RIGHT_CONTROL Hazel::Key::RightControl
	#define HZ_KEY_LEFT_SHIFT Hazel::Key::LeftShift
	#define HZ_KEY_RIGHT_SHIFT Hazel::Key::RightShift
	#define HZ_KEY_LEFT_ALT Hazel::Key::LeftAlt
	#define HZ_KEY_N Hazel::Key::N
	#define HZ_KEY_O Hazel::Key::O
	#define HZ_KEY_S Hazel::Key::S
	#define HZ_KEY_Z Hazel::Key::Z
	#define HZ_KEY_Y Hazel::Key::Y
	#define HZ_KEY_D Hazel::Key::D
	#define HZ_KEY_F Hazel::Key::F
	#define HZ_KEY_Q Hazel::Key::Q
	#define HZ_KEY_W Hazel::Key::W
	#define HZ_KEY_E Hazel::Key::E
	#define HZ_KEY_R Hazel::Key::R
	#define HZ_KEY_DELETE Hazel::Key::Delete
	#define HZ_MOUSE_BUTTON_LEFT Hazel::Mouse::ButtonLeft

	namespace
	{
		constexpr float kToolbarHeight = 44.0f;
		constexpr float kStatusBarHeight = 30.0f;
		thread_local int g_EditorBeginDisabledDepth = 0;

		ImTextureID ToImGuiTextureID(uint32_t rendererID)
		{
			return (ImTextureID)(static_cast<size_t>(rendererID));
		}

		bool StartsWithParentTraversal(const std::filesystem::path& path)
		{
			const auto relativeString = path.generic_string();
			return relativeString == ".." || relativeString.rfind("../", 0) == 0;
		}

		bool IsTextureAssetPath(const std::filesystem::path& path)
		{
			const auto extension = path.extension().string();
			return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".tga";
		}

		std::filesystem::path GetAvailableDuplicatePath(const std::filesystem::path& absolutePath)
		{
			if (!std::filesystem::exists(absolutePath))
				return absolutePath;

			const auto parent = absolutePath.parent_path();
			const auto stem = absolutePath.stem().string();
			const auto extension = absolutePath.extension().string();

			for (uint32_t index = 1; index < 512; index++)
			{
				const auto suffix = index == 1 ? " Copy" : " Copy " + std::to_string(index);
				const auto candidate = parent / (stem + suffix + extension);
				if (!std::filesystem::exists(candidate))
					return candidate;
			}

			return {};
		}

		void BeginDisabledCompat(bool disabled = true)
		{
			if (!disabled)
				return;

			g_EditorBeginDisabledDepth++;
			::ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ::ImGui::GetStyle().Alpha * 0.5f);
		}

		void EndDisabledCompat()
		{
			if (g_EditorBeginDisabledDepth <= 0)
				return;

			g_EditorBeginDisabledDepth--;
			::ImGui::PopStyleVar();
		}
	}

	EditorLayer::EditorLayer()
	    :Layer("EditorLayer"), m_CameraController(1280.0f / 720.0f)
	{
	}
	
	void EditorLayer::OnAttach()
	{
		if (!Project::HasActive())
			Project::New();

	    m_Texture = Hazel::Texture2D::Create(GetAssetPath("textures/Checkerboard.png").string());
		Hazel::FramebufferSpecification fbSpec;
		fbSpec.Attachments = {FramebufferTextureFormat::RGBA8,FramebufferTextureFormat::RED_INTEGER, FramebufferTextureFormat::Depth};
		fbSpec.Width = 1280;
		fbSpec.Height = 720;
		m_Framebuffer = Hazel::Framebuffer::Create(fbSpec);
		m_GameFramebuffer = Hazel::Framebuffer::Create(fbSpec);

		m_EditorCamera = EditorCamera(30.0f, 1.778f,0.1f, 1000.0f);
		m_ContentBrowserPanel.SetRootDirectory(Project::GetAssetDirectory());
		RefreshScriptEngine();
		LoadProjectStartSceneOrDefault();
		RunStartupSelfTestIfRequested();
	}
	void EditorLayer::OnDetach()
	{
		if (ScriptEngine::IsInitialized())
			ScriptEngine::Shutdown();
	}
	
	void EditorLayer::OnUpdate(Hazel::Timestep ts)
	{
	    HZ_PROFILE_FUNCTION();
		if (m_NotificationTimer > 0.0f)
			m_NotificationTimer = std::max(0.0f, m_NotificationTimer - ts);

		{
			HZ_PROFILE_SCOPE("CameraController::OnUpate");
			if (m_ViewportFocused || m_GameViewportFocused)
			{
				m_CameraController.OnUpdate(ts);
				m_EditorCamera.OnUpdate(ts);
			}
				
		}
		
		Hazel::Renderer2D::ResetStats();
		const auto sceneViewDirectives = SceneRenderFeatureDriver::BuildFrameDirectives(m_EditorScene ? m_EditorScene : m_ActiveScene);
		const auto gameViewDirectives = SceneRenderFeatureDriver::BuildFrameDirectives(m_ActiveScene);
		{
			HZ_PROFILE_SCOPE("Renderer Prep");
			m_Framebuffer->Bind();
			Hazel::RenderCommand::SetClearColor(sceneViewDirectives.ClearColor);
			Hazel::RenderCommand::Clear();
			m_Framebuffer->ClearAttachment(1,-1);
		}
	
		{	
			std::shared_ptr<Scene> sceneViewportScene = m_SceneState == SceneState::Edit ? m_EditorScene : m_ActiveScene;
			if (sceneViewportScene && m_ViewportSize.x > 0.0f && m_ViewportSize.y > 0.0f)
				sceneViewportScene->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);

			if (m_SceneState == SceneState::Edit)
			{
				if (m_EditorScene)
					m_EditorScene->OnUpdateEditor(ts, m_EditorCamera);
			}
			else if (m_SceneState == SceneState::Simulate)
			{
				if (m_ActiveScene)
					m_ActiveScene->OnUpdateSimulation(ts, m_EditorCamera);
			}

			UpdateSceneHoverState(sceneViewportScene);

			m_Framebuffer->Unbind();
		}

		{
			HZ_PROFILE_SCOPE("Game View Prep");
			m_GameFramebuffer->Bind();
			Hazel::RenderCommand::SetClearColor(gameViewDirectives.ClearColor);
			Hazel::RenderCommand::Clear();
			m_GameFramebuffer->ClearAttachment(1, -1);
		}

		{
			if (m_ActiveScene)
			{
				const glm::vec2 runtimeViewportSize =
					(m_GameViewportSize.x > 0.0f && m_GameViewportSize.y > 0.0f) ? m_GameViewportSize : m_ViewportSize;
				if (runtimeViewportSize.x > 0.0f && runtimeViewportSize.y > 0.0f)
					m_ActiveScene->OnViewportResize((uint32_t)runtimeViewportSize.x, (uint32_t)runtimeViewportSize.y);
			}

			if (m_SceneState == SceneState::Edit)
			{
				m_ActiveScene->OnRenderRuntimePreview();
			}
			else if (m_SceneState == SceneState::Play)
			{
				m_ActiveScene->OnUpdateRuntime(ts);
			}
			else if (m_SceneState == SceneState::Simulate)
			{
				m_ActiveScene->OnRenderRuntimePreview();
			}

			m_GameFramebuffer->Unbind();
		}


	}
	
	void EditorLayer::OnImGuiRender()
	{	
		HZ_PROFILE_FUNCTION();
	
		static bool dockingEnabled = true;	
		static bool dockspaceOpen = true;
	    static bool opt_fullscreen = true;
	    static bool opt_padding = false;
	    static ImGuiDockNodeFlags dockspace_flags = ImGuiDockNodeFlags_None;
	
	    // We are using the ImGuiWindowFlags_NoDocking flag to make the parent window not dockable into,
	    // because it would be confusing to have two docking targets within each others.
	    ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
	    if (opt_fullscreen)
	   	{
	    	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	    	ImGui::SetNextWindowPos(viewport->Pos);
	    	ImGui::SetNextWindowSize(viewport->Size);
	    	ImGui::SetNextWindowViewport(viewport->ID);
	    	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	    	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	    	window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
	    	window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
	    }
	    else
	    {
	        dockspace_flags &= ~ImGuiDockNodeFlags_PassthruCentralNode;
	    }
	
	    // When using ImGuiDockNodeFlags_PassthruCentralNode, DockSpace() will render our background
	    // and handle the pass-thru hole, so we ask Begin() to not render a background.
	    if (dockspace_flags & ImGuiDockNodeFlags_PassthruCentralNode)
	        window_flags |= ImGuiWindowFlags_NoBackground;
	
	    // Important: note that we proceed even if Begin() returns false (aka window is collapsed).
	    // This is because we want to keep our DockSpace() active. If a DockSpace() is inactive,
	    // all active windows docked into it will lose their parent and become undocked.
	    // We cannot preserve the docking relationship between an active window and an inactive docking, otherwise
	    // any change of dockspace/settings would lead to windows being stuck in limbo and never being visible.
	    if (!opt_padding)
	        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	    ImGui::Begin("DockSpace Demo", &dockspaceOpen, window_flags);
	    if (!opt_padding)
	        ImGui::PopStyleVar();
	
	    if (opt_fullscreen)
	        ImGui::PopStyleVar(2);
	
	    // Submit the DockSpace
	    ImGuiIO& io = ImGui::GetIO();
		ImGuiStyle& style =ImGui::GetStyle();
		float minWinSizeX = style.WindowMinSize.x;
		style.WindowMinSize.x =370.0f;
	    if (io.ConfigFlags & ImGuiConfigFlags_DockingEnable)
	    {
	        ImGuiID dockspace_id = ImGui::GetID("MyDockSpace");
	        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), dockspace_flags);
			if (m_ResetDockspaceLayout)
			{
				SetupDefaultDockspace(dockspace_id);
				m_ResetDockspaceLayout = false;
			}
	    }
		 style.WindowMinSize.x = minWinSizeX;
	
	    if (ImGui::BeginMenuBar())
	    {
	        if (ImGui::BeginMenu("File"))
	        {
				if(ImGui::MenuItem("New Project"))
				{
					NewProject();
				}
				if(ImGui::MenuItem("Open Project..."))
				{
					OpenProject();
				}
				if(ImGui::MenuItem("Save Project"))
				{
					SaveProject();
				}
				ImGui::Separator();
				if(ImGui::MenuItem("New","Ctrl+N"))
				{
					NewScene();
				}
				if(ImGui::MenuItem("Open...","Ctrl+O"))
				{	
					OpenScene();
					// SceneSerializer serializer(m_ActiveScene);
					// serializer.Deserialize("test.hazel");		
				}

				if(ImGui::MenuItem("Save As...","Ctrl+Shift+S"))
				{	
					SaveSceneAs();
				}
				if(ImGui::MenuItem("Save","Ctrl+S"))
				{
					SaveScene();
				}

	            if (ImGui::MenuItem("Exit"))  Hazel::Application::Get().Close();
			
	            ImGui::EndMenu();
	        }
			if (ImGui::BeginMenu("Entity"))
			{
				BeginDisabledCompat(m_SceneState != SceneState::Edit);
				DrawCreateEntityMenuItems();
				EndDisabledCompat();
				ImGui::EndMenu();
			}
		
	        ImGui::EndMenuBar();
	    }

		DrawToolbar();
		
		
		
		const auto hierarchyResult = m_SceneHierarchyPanel.OnImGuiRender();
		if (hierarchyResult.EditSessionStarted)
			BeginSceneEditSession();
		if (hierarchyResult.EditSessionCommitted)
			CommitSceneEditSession();
		HandleSceneHierarchyAction(m_SceneHierarchyPanel.ConsumePendingAction());
		if (hierarchyResult.SceneChanged)
			MarkSceneDirty();
		m_ContentBrowserPanel.OnImGuiRender();
		HandleContentBrowserAction(m_ContentBrowserPanel.ConsumePendingAction());
	
		ImGui::Begin("Viewport");
		{
			const bool playing = m_SceneState == SceneState::Play;
			const bool simulating = m_SceneState == SceneState::Simulate;
			const ImVec4 modeColor = playing
				? ImVec4(0.95f, 0.45f, 0.25f, 1.0f)
				: (simulating ? ImVec4(0.97f, 0.78f, 0.24f, 1.0f) : ImVec4(0.70f, 0.78f, 0.92f, 1.0f));
			const char* modeText = playing
				? "Play Mode: runtime scene is active and editing is paused."
				: (simulating ? "Simulate Mode: physics and scripts advance on a runtime copy while editing stays paused." : "Edit Mode: use W/E/R for gizmos. Ctrl + D duplicates the selected entity.");
			ImGui::TextColored(modeColor, modeText);
			if (m_SceneState == SceneState::Edit)
			{
				ImGui::SameLine();
				ImGui::TextDisabled(m_SceneDirty ? "| Unsaved Changes" : "| Saved");
			}
			ImGui::Separator();
		}

		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.09f, 0.11f, 1.0f));
		ImGui::BeginChild("SceneViewportCard", ImVec2(0.0f, ImGui::GetContentRegionAvail().y * 0.62f), true);
		ImGui::TextUnformatted("Scene View");
		ImGui::SameLine();
		ImGui::TextDisabled("Edit Camera + Gizmos");

		auto viewportOffset = ImGui::GetCursorPos();

		m_ViewportFocused = ImGui::IsWindowFocused();
		m_ViewportHovered = ImGui::IsWindowHovered();
		Application::Get().GetImGuiLayer()->BlockEvents(!m_ViewportFocused && !m_ViewportHovered);

		ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
		if (m_ViewportSize != *((glm::vec2*)& viewportPanelSize) && (viewportPanelSize.x>0 || viewportPanelSize.y>0))
		{
			m_Framebuffer->Resize((uint32_t)viewportPanelSize.x,(uint32_t)viewportPanelSize.y);
			m_ViewportSize = { viewportPanelSize.x, viewportPanelSize.y };
			m_CameraController.OnResize(viewportPanelSize.x, viewportPanelSize.y);
			m_EditorCamera.SetViewportSize(viewportPanelSize.x, viewportPanelSize.y);
			if (m_EditorScene)
				m_EditorScene->OnViewportResize((uint32_t)viewportPanelSize.x,(uint32_t)viewportPanelSize.y);
		}
		
		uint32_t textureID = m_Framebuffer->GetColorAttachmentRendererID();
		ImGui::Image(ToImGuiTextureID(textureID), ImVec2(m_ViewportSize.x, m_ViewportSize.y), ImVec2{0,1}, ImVec2{1,0});


		auto windowSize = ImGui::GetWindowSize();
		ImVec2 minBound = ImGui::GetWindowPos();
		minBound.x += viewportOffset.x;
		minBound.y += viewportOffset.y;

		ImVec2 maxBound = {minBound.x + windowSize.x, minBound.y + windowSize.y};

		m_ViewportBounds[0] = {minBound.x, minBound.y};
		m_ViewportBounds[1] = {maxBound.x, maxBound.y};

		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		if(selectedEntity && m_GizmoType != -1) 
		{	
			
			ImGuizmo::SetOrthographic(false);
			ImGuizmo::SetDrawlist();


			float windowWidth = (float)ImGui::GetWindowWidth();
			float windowHeight = (float)ImGui::GetWindowHeight();
			ImGuizmo::SetRect(ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, windowWidth, windowHeight);

			// auto cameraEntity = m_ActiveScene->GetPrimaryCameraEntity();
			// const auto& camera = cameraEntity.GetComponent<CameraComponent>().Camera;
			// const glm::mat4& cameraProjection = camera.GetProjection();
			// glm::mat4 cameraView = glm::inverse(cameraEntity.GetComponent<TransformComponent>().GetTransform());

			const glm::mat4& cameraProjection = m_EditorCamera.GetProjection();
			glm::mat4 cameraView = m_EditorCamera.GetViewMatrix();

			
			auto& tc = selectedEntity.GetComponent<TransformComponent>();
			glm::mat4 transform = tc.GetTransform();

				//Snapping
			bool snap = Input::IsKeyPressed(HZ_KEY_LEFT_CONTROL);
			float snapValue = 0.5f;
			if(m_GizmoType == ImGuizmo::OPERATION::ROTATE)
					snapValue = 45.0f;
			float snapValues[3] = {snapValue, snapValue, snapValue}; 

			ImGuizmo::Manipulate(glm::value_ptr(cameraView), glm::value_ptr(cameraProjection),
					(ImGuizmo::OPERATION)m_GizmoType, ImGuizmo::LOCAL, glm::value_ptr(transform));
			
	
			if(ImGuizmo::IsUsing())
			{
				if (!m_GizmoEditActive)
				{
					BeginSceneEditSession();
					m_GizmoEditActive = true;
				}
				glm::vec3 translation, rotation, scale;
				Math::DecomposeTransform(transform, translation, rotation, scale);

				glm::vec3 deltaRotation = rotation - tc.Rotation;
				tc.Translation = translation;
				tc.Rotation += deltaRotation;
				tc.Scale = scale;
				MarkSceneDirty();
			}
			else if (m_GizmoEditActive)
			{
				m_GizmoEditActive = false;
				CommitSceneEditSession();
			}
		}

		DrawSelectionOverlay();
		DrawViewportDropTarget();

	    ImGui::EndChild();
		ImGui::PopStyleColor();
		ImGui::PopStyleVar();

		ImGui::Spacing();
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
		const auto gameViewDirectives = SceneRenderFeatureDriver::BuildFrameDirectives(m_ActiveScene);
		const ImVec4 gameViewBackground = gameViewDirectives.HighlightGameView
			? ImVec4(gameViewDirectives.AccentColor.r, gameViewDirectives.AccentColor.g, gameViewDirectives.AccentColor.b, 0.26f)
			: ImVec4(0.06f, 0.07f, 0.09f, 1.0f);
		ImGui::PushStyleColor(ImGuiCol_ChildBg, gameViewBackground);
		ImGui::BeginChild("GameViewportCard", ImVec2(0.0f, 0.0f), true);
		ImGui::TextUnformatted("Game View");
		ImGui::SameLine();
		const char* gameViewLabel = m_SceneState == SceneState::Play
			? "Runtime Camera"
			: (m_SceneState == SceneState::Simulate ? "Simulation Preview" : "Runtime Preview");
		ImGui::TextDisabled("%s", gameViewLabel);
		ImGui::SameLine();
		ImGui::TextColored(
			m_SceneState == SceneState::Play ? ImVec4(0.95f, 0.45f, 0.25f, 1.0f) :
			(m_SceneState == SceneState::Simulate ? ImVec4(0.97f, 0.78f, 0.24f, 1.0f) : ImVec4(0.58f, 0.64f, 0.72f, 1.0f)),
			"| %s",
			m_SceneState == SceneState::Play ? "Live" : (m_SceneState == SceneState::Simulate ? "Simulating" : "Preview"));
		if (gameViewDirectives.Summary.RequestCount > 0)
		{
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(gameViewDirectives.AccentColor.r, gameViewDirectives.AccentColor.g, gameViewDirectives.AccentColor.b, 1.0f),
				"| Feature Bridge Active");
		}
		m_GameViewportFocused = ImGui::IsWindowFocused();
		m_GameViewportHovered = ImGui::IsWindowHovered();
		ImVec2 gameViewportPanelSize = ImGui::GetContentRegionAvail();
		if (m_GameViewportSize != *((glm::vec2*)&gameViewportPanelSize) && (gameViewportPanelSize.x > 0 || gameViewportPanelSize.y > 0))
		{
			m_GameFramebuffer->Resize((uint32_t)gameViewportPanelSize.x, (uint32_t)gameViewportPanelSize.y);
			m_GameViewportSize = { gameViewportPanelSize.x, gameViewportPanelSize.y };
			if (m_ActiveScene)
				m_ActiveScene->OnViewportResize((uint32_t)gameViewportPanelSize.x, (uint32_t)gameViewportPanelSize.y);
		}
		uint32_t gameTextureID = m_GameFramebuffer->GetColorAttachmentRendererID();
		ImGui::Image(ToImGuiTextureID(gameTextureID), ImVec2(m_GameViewportSize.x, m_GameViewportSize.y), ImVec2{0,1}, ImVec2{1,0});
		ImGui::EndChild();
		ImGui::PopStyleColor();
		ImGui::PopStyleVar();

		ImGui::End();

		DrawStatusBar();
		DrawNotificationToast();
		ImGui::End();
	
	}
	
	
	
	void EditorLayer::OnEvent(Hazel::Event &e)
	{
	    m_CameraController.OnEvent(e);
		m_EditorCamera.OnEvent(e);
		EventDispatcher dispatcher(e);
		dispatcher.Dispatch<KeyPressedEvent>(HZ_BIND_EVENT_FN(EditorLayer::OnKeyPressed));
		dispatcher.Dispatch<MouseButtonPressedEvent>(HZ_BIND_EVENT_FN(EditorLayer::OnMouseButtonPressed));
	}


	bool EditorLayer::OnKeyPressed(KeyPressedEvent& e)
	{
		// Shortcuts
		if (e.IsRepeat())
			return false;

		bool control = Input::IsKeyPressed(HZ_KEY_LEFT_CONTROL) || Input::IsKeyPressed(HZ_KEY_RIGHT_CONTROL );
		bool shift = Input::IsKeyPressed(HZ_KEY_LEFT_SHIFT ) || Input::IsKeyPressed(HZ_KEY_RIGHT_SHIFT );

		switch (e.GetKeyCode())
		{
			case HZ_KEY_N:
			{
				if (control)
					NewScene();

				break;
			}
			case HZ_KEY_O:
			{
				if (control)
					OpenProject();

				break;
			}
			case HZ_KEY_S:
			{
				if (control)
				{
					if (shift)
						SaveSceneAs();
					else
						SaveScene();
				}

				break;
			}
			case HZ_KEY_Z:
			{
				if (control && !shift)
					UndoLastAction();
				else if (control && shift)
					RedoLastAction();

				break;
			}
			case HZ_KEY_Y:
			{
				if (control)
					RedoLastAction();

				break;
			}

			// Scene Commands
			case HZ_KEY_D:
			{
				if (control)
					OnDuplicateEntity();

				break;
			}
			case HZ_KEY_F:
			{
				if (m_SceneState == SceneState::Edit && !control && !shift && !ImGui::GetIO().WantTextInput)
					FocusSelectedEntity();
				break;
			}

			//  Gizmos
			case HZ_KEY_Q:
			{
				if (!ImGuizmo::IsUsing())
					m_GizmoType = -1;
				break;
			}
			case HZ_KEY_W:
			{
				if (!ImGuizmo::IsUsing())
					m_GizmoType = ImGuizmo::OPERATION::TRANSLATE;
				break;
			}
			case HZ_KEY_E:
			{
				if (!ImGuizmo::IsUsing())
					m_GizmoType = ImGuizmo::OPERATION::ROTATE;
				break;
			}
			case HZ_KEY_R:
			{
				if (control)
				{
					ReloadScriptAssembly();
				}
				else
				{
					if (!ImGuizmo::IsUsing())
						m_GizmoType = ImGuizmo::OPERATION::SCALE;
				}
			 	break;
			}
			// case HZ_KEY_DELETE:
			case HZ_KEY_DELETE:
			{
				if (!ImGui::GetIO().WantTextInput && m_SceneState == SceneState::Edit)
				{
					Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
					if (selectedEntity)
						HandleSceneHierarchyAction({ SceneHierarchyPanel::ActionType::DeleteEntity, selectedEntity.GetUUID() });
				}
				break;
			}
		}

		return false;
	}

	bool EditorLayer::OnMouseButtonPressed(MouseButtonPressedEvent& e)
	{
		if (e.GetMouseButton() == HZ_MOUSE_BUTTON_LEFT )
		{
			if (m_ViewportHovered && !ImGuizmo::IsOver() && !Input::IsKeyPressed(HZ_KEY_LEFT_ALT))
			{
				if (m_SceneState == SceneState::Edit && (Input::IsKeyPressed(HZ_KEY_LEFT_SHIFT) || Input::IsKeyPressed(HZ_KEY_RIGHT_SHIFT)))
				{
					const bool alignToNormal = Input::IsKeyPressed(HZ_KEY_LEFT_CONTROL) || Input::IsKeyPressed(HZ_KEY_RIGHT_CONTROL);
					if (PlaceSelectedEntityOnHoveredTerrain(alignToNormal))
						return true;
				}

				if (m_HoveredEntity)
					m_SceneHierarchyPanel.SetSelectedEntity(m_HoveredEntity);
			}
		}
		return false;
	}

	bool EditorLayer::GetSceneViewportMousePosition(glm::vec2& outViewportPosition) const
	{
		if (m_ViewportSize.x <= 0.0f || m_ViewportSize.y <= 0.0f)
			return false;

		auto [mouseX, mouseY] = ImGui::GetMousePos();
		mouseX -= m_ViewportBounds[0].x;
		mouseY -= m_ViewportBounds[0].y;
		const glm::vec2 viewportBoundsSize = m_ViewportBounds[1] - m_ViewportBounds[0];
		mouseY = viewportBoundsSize.y - mouseY;
		if (mouseX < 0.0f || mouseY < 0.0f || mouseX >= viewportBoundsSize.x || mouseY >= viewportBoundsSize.y)
			return false;

		outViewportPosition = { mouseX, mouseY };
		return true;
	}

	bool EditorLayer::TryGetSceneViewportRay(glm::vec3& outOrigin, glm::vec3& outDirection) const
	{
		glm::vec2 viewportMousePosition(0.0f);
		if (!GetSceneViewportMousePosition(viewportMousePosition))
			return false;

		if (m_ViewportSize.x <= 0.0f || m_ViewportSize.y <= 0.0f)
			return false;

		const float ndcX = (viewportMousePosition.x / m_ViewportSize.x) * 2.0f - 1.0f;
		const float ndcY = (viewportMousePosition.y / m_ViewportSize.y) * 2.0f - 1.0f;
		const glm::vec4 rayClip = { ndcX, ndcY, -1.0f, 1.0f };
		const glm::mat4 inverseProjection = glm::inverse(m_EditorCamera.GetProjection());
		glm::vec4 rayView = inverseProjection * rayClip;
		rayView = { rayView.x, rayView.y, -1.0f, 0.0f };

		const glm::mat4 inverseView = glm::inverse(m_EditorCamera.GetViewMatrix());
		const glm::vec3 worldDirection = glm::normalize(glm::vec3(inverseView * rayView));
		if (glm::length(worldDirection) <= 0.000001f)
			return false;

		outOrigin = m_EditorCamera.GetPosition();
		outDirection = worldDirection;
		return true;
	}

	void EditorLayer::UpdateSceneHoverState(const std::shared_ptr<Scene>& sceneViewportScene)
	{
		m_HoveredEntity = {};
		m_HasHoveredTerrainPoint = false;
		m_HoveredTerrainNormal = { 0.0f, 1.0f, 0.0f };

		glm::vec2 viewportMousePosition(0.0f);
		if (!GetSceneViewportMousePosition(viewportMousePosition))
			return;

		if (sceneViewportScene)
		{
			const int mouseX = static_cast<int>(viewportMousePosition.x);
			const int mouseY = static_cast<int>(viewportMousePosition.y);
			const int pixelData = m_Framebuffer->ReadPixel(1, mouseX, mouseY);
			if (pixelData != -1)
				m_HoveredEntity = Entity((entt::entity)pixelData, sceneViewportScene.get());

			glm::vec3 rayOrigin(0.0f);
			glm::vec3 rayDirection(0.0f);
			if (TryGetSceneViewportRay(rayOrigin, rayDirection))
			{
				glm::vec3 terrainHitPoint(0.0f);
				if (sceneViewportScene->RaycastTerrain(rayOrigin, rayDirection, terrainHitPoint))
				{
					m_HoveredTerrainPoint = terrainHitPoint;
					m_HasHoveredTerrainPoint = true;
					float sampledHeight = 0.0f;
					glm::vec3 sampledNormal(0.0f, 1.0f, 0.0f);
					if (sceneViewportScene->SampleTerrainSurface(terrainHitPoint.x, terrainHitPoint.z, sampledHeight, sampledNormal))
						m_HoveredTerrainNormal = sampledNormal;
				}
			}
		}
	}

	bool EditorLayer::PlaceSelectedEntityOnHoveredTerrain(bool alignToNormal)
	{
		if (!m_HasHoveredTerrainPoint || m_SceneState != SceneState::Edit || !m_EditorScene)
			return false;

		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		if (!selectedEntity || !selectedEntity.HasComponent<TransformComponent>())
			return false;

		auto& transform = selectedEntity.GetComponent<TransformComponent>();
		if (glm::distance(transform.Translation, m_HoveredTerrainPoint) <= 0.0001f)
		{
			if (!alignToNormal)
				return false;
		}

		CaptureUndoSnapshot();
		transform.Translation = m_HoveredTerrainPoint;
		if (alignToNormal)
		{
			glm::vec3 terrainNormal = glm::normalize(m_HoveredTerrainNormal);
			if (glm::length(terrainNormal) <= 0.000001f)
				terrainNormal = { 0.0f, 1.0f, 0.0f };

			glm::quat currentOrientation = glm::quat(transform.Rotation);
			glm::vec3 forward = glm::rotate(currentOrientation, glm::vec3(0.0f, 0.0f, -1.0f));
			glm::vec3 tangentForward = forward - terrainNormal * glm::dot(forward, terrainNormal);
			if (glm::length(tangentForward) <= 0.0001f)
			{
				tangentForward = glm::cross(terrainNormal, glm::vec3(1.0f, 0.0f, 0.0f));
				if (glm::length(tangentForward) <= 0.0001f)
					tangentForward = glm::cross(terrainNormal, glm::vec3(0.0f, 0.0f, 1.0f));
			}
			tangentForward = glm::normalize(tangentForward);

			glm::vec3 right = glm::normalize(glm::cross(tangentForward, terrainNormal));
			tangentForward = glm::normalize(glm::cross(terrainNormal, right));

			const glm::mat3 rotationBasis(right, terrainNormal, -tangentForward);
			transform.Rotation = glm::eulerAngles(glm::quat_cast(rotationBasis));
		}
		m_SceneHierarchyPanel.SetSelectedEntity(selectedEntity);
		MarkSceneDirty();
		PushNotification(std::string(alignToNormal ? "Placed and aligned entity: " : "Placed entity on terrain: ") + selectedEntity.GetName());
		return true;
	}

	void EditorLayer::NewProject()
	{
		Project::New();
		m_ProjectPath = Project::GetProjectDirectory() / (Project::GetActive()->GetConfig().Name + ".hproj");
		Project::SaveActive(m_ProjectPath);
		m_ContentBrowserPanel.SetRootDirectory(Project::GetAssetDirectory());
		RefreshScriptEngine();
		LoadProjectStartSceneOrDefault();
	}

	void EditorLayer::OpenProject(const std::filesystem::path& path)
	{
		if (!Project::Load(path))
			return;

		m_ProjectPath = path;
		m_ContentBrowserPanel.SetRootDirectory(Project::GetAssetDirectory());
		RefreshScriptEngine();
		LoadProjectStartSceneOrDefault();
	}

	bool EditorLayer::OpenProject()
	{
		std::string filepath = FileDialogs::OpenFile("Hazel Project (*.hproj)\0*.hproj\0");
		if (filepath.empty())
			return false;

		OpenProject(filepath);
		return Project::HasActive();
	}

	void EditorLayer::SaveProject()
	{
		if (!Project::HasActive())
			return;

		if (m_ProjectPath.empty())
			m_ProjectPath = Project::GetProjectDirectory() / (Project::GetActive()->GetConfig().Name + ".hproj");

		if (!m_EditorScenePath.empty())
			SyncProjectStartScene(m_EditorScenePath);

		Project::SaveActive(m_ProjectPath);
	}

	void EditorLayer::NewScene()
	{
		if (m_SceneState != SceneState::Edit)
			OnSceneStop();

		auto newScene = BuildDefaultSceneTemplate();
		SetEditorScene(newScene);
	}

	void EditorLayer::OpenScene()
	{
		std::string filepath = FileDialogs::OpenFile("Hazel Scene (*.hazel)\0*.hazel\0");
		if (!filepath.empty())
			OpenScene(filepath);
	}

	void EditorLayer::OpenScene(const std::filesystem::path& path)
	{
		if (m_SceneState != SceneState::Edit)
			OnSceneStop();

		const auto scenePath = SanitizeSceneAssetPath(path);
		if (scenePath.empty())
			return;

		if (scenePath.extension().string() != ".hazel")
		{
			HZ_WARN("Could not load {0} - not a scene file", scenePath.filename().string());
			return;
		}
		
		std::shared_ptr<Scene> newScene = std::make_shared<Scene>();
		newScene->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		SceneSerializer serializer(newScene);
		if (serializer.Deserialize(scenePath.string()))
		{
			SetEditorScene(newScene, scenePath);
			MarkSceneClean();
			PushNotification("Opened scene: " + scenePath.filename().string());
		}
	}

	void EditorLayer::SaveScene()
	{
		if (!m_EditorScenePath.empty())
		{
			SyncProjectStartScene(m_EditorScenePath);
			SerializeScene(m_EditorScene, m_EditorScenePath);
			SaveProject();
			MarkSceneClean();
			PushNotification("Saved scene: " + m_EditorScenePath.filename().string());
		}
		else
			SaveSceneAs();
	}

	void EditorLayer::SaveSceneAs()
	{
		const auto initialDirectory = Project::HasActive()
			? Project::GetAssetDirectory()
			: std::filesystem::current_path();
		std::string filepath = FileDialogs::SaveFileInDirectory("Hazel Scene (*.hazel)\0*.hazel\0", initialDirectory);
		if (!filepath.empty())
		{
			const auto scenePath = SanitizeSceneAssetPath(filepath);
			if (scenePath.empty())
				return;

			SerializeScene(m_EditorScene, scenePath);
			SetEditorScene(m_EditorScene, scenePath);
			SaveProject();
			MarkSceneClean();
			PushNotification("Saved scene as: " + scenePath.filename().string());
		}
	}

	void EditorLayer::SerializeScene(std::shared_ptr<Scene> scene, const std::filesystem::path& path)
	{
		SceneSerializer serializer(scene);
		serializer.Serialize(path.string());
	}

	
	void EditorLayer::OnDuplicateEntity()
	{
		if (m_SceneState != SceneState::Edit)
			return;

		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		if (selectedEntity)
		{
			CaptureUndoSnapshot();
			Entity newEntity = m_EditorScene->DuplicateEntity(selectedEntity);
			m_SceneHierarchyPanel.SetSelectedEntity(newEntity);
			MarkSceneDirty();
			PushNotification("Duplicated entity: " + newEntity.GetName());
		}
	}

	void EditorLayer::OnScenePlay()
	{
		if (m_SceneState != SceneState::Edit)
			return;

		CommitSceneEditSession();
		m_SceneState = SceneState::Play;
		m_ActiveScene = Scene::Copy(m_EditorScene);
		const glm::vec2 runtimeViewportSize =
			(m_GameViewportSize.x > 0.0f && m_GameViewportSize.y > 0.0f) ? m_GameViewportSize : m_ViewportSize;
		if (runtimeViewportSize.x > 0.0f && runtimeViewportSize.y > 0.0f)
			m_ActiveScene->OnViewportResize((uint32_t)runtimeViewportSize.x, (uint32_t)runtimeViewportSize.y);
		m_ActiveScene->OnRuntimeStart();
		m_SceneHierarchyPanel.SetContext(m_ActiveScene);
		m_SceneHierarchyPanel.SetReadOnly(true);
	}

	void EditorLayer::OnSceneSimulate()
	{
		if (m_SceneState != SceneState::Edit)
			return;

		CommitSceneEditSession();
		m_SceneState = SceneState::Simulate;
		m_ActiveScene = Scene::Copy(m_EditorScene);
		const glm::vec2 runtimeViewportSize =
			(m_GameViewportSize.x > 0.0f && m_GameViewportSize.y > 0.0f) ? m_GameViewportSize : m_ViewportSize;
		if (runtimeViewportSize.x > 0.0f && runtimeViewportSize.y > 0.0f)
			m_ActiveScene->OnViewportResize((uint32_t)runtimeViewportSize.x, (uint32_t)runtimeViewportSize.y);
		m_ActiveScene->OnSimulationStart();
		m_SceneHierarchyPanel.SetContext(m_ActiveScene);
		m_SceneHierarchyPanel.SetReadOnly(true);
	}

	void EditorLayer::OnSceneStop()
	{
		if (m_SceneState == SceneState::Edit)
			return;

		if (m_ActiveScene)
		{
			if (m_SceneState == SceneState::Play)
				m_ActiveScene->OnRuntimeStop();
			else if (m_SceneState == SceneState::Simulate)
				m_ActiveScene->OnSimulationStop();
		}

		m_SceneState = SceneState::Edit;
		m_ActiveScene = m_EditorScene;
		m_ActiveScene->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		m_SceneHierarchyPanel.SetContext(m_ActiveScene);
		m_SceneHierarchyPanel.SetReadOnly(false);
	}

	Entity EditorLayer::CreateEntity(const std::string& name)
	{
		CaptureUndoSnapshot();
		Entity entity = m_EditorScene->CreateEntity(name);
		PlaceEntityInFrontOfCamera(entity);
		m_SceneHierarchyPanel.SetSelectedEntity(entity);
		MarkSceneDirty();
		PushNotification("Created entity: " + name);
		return entity;
	}

	Entity EditorLayer::CreateCameraEntity()
	{
		Entity entity = CreateEntity("Camera");
		auto& camera = entity.AddComponent<CameraComponent>();
		ConfigureDefaultPerspectiveCamera(camera);
		camera.Primary = !m_EditorScene->GetPrimaryCameraEntity();
		entity.GetComponent<TransformComponent>().Translation.z += 4.0f;
		return entity;
	}

	Entity EditorLayer::CreateSpriteEntity()
	{
		Entity entity = CreateEntity("Sprite");
		entity.AddComponent<SpriteRendererComponent>(glm::vec4{ 0.2f, 0.7f, 0.3f, 1.0f });
		return entity;
	}

	Entity EditorLayer::CreateSpriteEntity(const std::string& name, const std::filesystem::path& texturePath)
	{
		Entity entity = CreateEntity(name);
		auto& sprite = entity.AddComponent<SpriteRendererComponent>(glm::vec4{ 1.0f });
		sprite.Texture = Texture2D::Create(texturePath.string());
		PushNotification("Placed sprite from asset: " + texturePath.filename().string());
		return entity;
	}

	Entity EditorLayer::CreateCircleEntity()
	{
		Entity entity = CreateEntity("Circle");
		entity.AddComponent<CircleRendererComponent>();
		return entity;
	}

	Entity EditorLayer::CreatePhysicsEntity()
	{
		Entity entity = CreateEntity("Physics Body");
		entity.AddComponent<SpriteRendererComponent>(glm::vec4{ 0.85f, 0.55f, 0.2f, 1.0f });
		entity.AddComponent<Rigidbody2DComponent>();
		entity.AddComponent<BoxCollider2DComponent>();
		return entity;
	}

	Entity EditorLayer::CreateMeshEntity()
	{
		Entity entity = CreateEntity("Mesh");
		auto& mesh = entity.AddComponent<MeshRendererComponent>();
		mesh.MeshAsset = "Models/PreviewCube.obj";
		mesh.MaterialAsset = "Materials/PreviewCube.mat";
		mesh.TintColor = { 0.82f, 0.84f, 0.88f, 1.0f };
		return entity;
	}

	Entity EditorLayer::CreateDirectionalLightEntity()
	{
		Entity entity = CreateEntity("Directional Light");
		entity.AddComponent<DirectionalLightComponent>();
		return entity;
	}

	Entity EditorLayer::CreatePointLightEntity()
	{
		Entity entity = CreateEntity("Point Light");
		entity.AddComponent<PointLightComponent>();
		return entity;
	}

	Entity EditorLayer::CreateSkyboxEntity()
	{
		Entity entity = CreateEntity("Skybox");
		auto& skybox = entity.AddComponent<SkyboxComponent>();
		skybox.CubemapAsset = "Skybox/Default";
		return entity;
	}

	Entity EditorLayer::CreateWaterEntity()
	{
		Entity entity = CreateEntity("Water");
		auto& water = entity.AddComponent<WaterComponent>();
		water.Height = 0.0f;
		PlaceEntityInFrontOfCamera(entity, 6.5f);
		return entity;
	}

	Entity EditorLayer::CreateTerrainEntity()
	{
		Entity entity = CreateEntity("Terrain");
		auto& terrain = entity.AddComponent<TerrainComponent>();
		terrain.WorldSize = { 80.0f, 80.0f };
		entity.GetComponent<TransformComponent>().Translation = { 0.0f, -1.0f, 0.0f };
		return entity;
	}

	Entity EditorLayer::CreateParticleEmitterEntity()
	{
		Entity entity = CreateEntity("Particle Emitter");
		entity.AddComponent<ParticleEmitterComponent>();
		PlaceEntityInFrontOfCamera(entity, 4.5f, 1.25f);
		return entity;
	}

	Entity EditorLayer::CreateFogEntity()
	{
		Entity entity = CreateEntity("Fog Volume");
		entity.AddComponent<FogComponent>();
		return entity;
	}

	Entity EditorLayer::CreatePostProcessVolumeEntity()
	{
		Entity entity = CreateEntity("Post Process");
		entity.AddComponent<PostProcessVolumeComponent>();
		return entity;
	}

	Entity EditorLayer::CreateEnvironmentProbeEntity()
	{
		Entity entity = CreateEntity("Environment Probe");
		auto& probe = entity.AddComponent<EnvironmentProbeComponent>();
		probe.CubemapAsset = "Skybox/Default";
		PlaceEntityInFrontOfCamera(entity, 5.5f, -1.25f);
		return entity;
	}

	void EditorLayer::ConfigureDefaultPerspectiveCamera(CameraComponent& cameraComponent) const
	{
		cameraComponent.PerspectiveProjection = true;
		cameraComponent.Camera.SetProjectionType(SceneCamera::ProjectionType::Perspective);
		cameraComponent.Camera.SetPerspectiveVerticalFOV(glm::radians(50.0f));
		cameraComponent.Camera.SetPerspectiveNearClip(0.01f);
		cameraComponent.Camera.SetPerspectiveFarClip(1000.0f);
		if (m_ViewportSize.x > 0.0f && m_ViewportSize.y > 0.0f)
			cameraComponent.Camera.SetViewportSize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
	}

	void EditorLayer::PlaceEntityInFrontOfCamera(Entity entity, float distance, float horizontalOffset)
	{
		if (!entity || !entity.HasComponent<TransformComponent>())
			return;

		if (TryPlaceEntityInFrontOfPrimaryCamera(entity, distance, horizontalOffset))
			return;

		auto& transform = entity.GetComponent<TransformComponent>();
		const glm::vec3 forward = m_EditorCamera.GetForwardDirection();
		const glm::vec3 right = m_EditorCamera.GetRightDirection();
		transform.Translation = m_EditorCamera.GetPosition() + forward * distance + right * horizontalOffset;
		if (m_EditorScene)
		{
			float terrainHeight = 0.0f;
			if (m_EditorScene->SampleTerrainHeight(transform.Translation.x, transform.Translation.z, terrainHeight))
				transform.Translation.y = terrainHeight;
		}
	}

	bool EditorLayer::TryPlaceEntityInFrontOfPrimaryCamera(Entity entity, float distance, float horizontalOffset)
	{
		if (!m_EditorScene || !entity || !entity.HasComponent<TransformComponent>())
			return false;

		Entity primaryCamera = m_EditorScene->GetPrimaryCameraEntity();
		if (!primaryCamera || !primaryCamera.HasComponent<TransformComponent>())
			return false;

		const auto& cameraTransform = primaryCamera.GetComponent<TransformComponent>();
		const glm::quat cameraOrientation = glm::quat(cameraTransform.Rotation);
		const glm::vec3 forward = cameraOrientation * glm::vec3(0.0f, 0.0f, -1.0f);
		const glm::vec3 right = cameraOrientation * glm::vec3(1.0f, 0.0f, 0.0f);

		auto& transform = entity.GetComponent<TransformComponent>();
		transform.Translation = cameraTransform.Translation + forward * distance + right * horizontalOffset;
		float terrainHeight = 0.0f;
		if (m_EditorScene->SampleTerrainHeight(transform.Translation.x, transform.Translation.z, terrainHeight))
			transform.Translation.y = terrainHeight;
		return true;
	}

	void EditorLayer::DrawCreateEntityMenuItems()
	{
		if (ImGui::MenuItem("Empty Entity"))
			CreateEntity("Empty Entity");
		if (ImGui::MenuItem("Camera"))
			CreateCameraEntity();
		if (ImGui::MenuItem("Sprite"))
			CreateSpriteEntity();
		if (ImGui::MenuItem("Mesh"))
			CreateMeshEntity();
		if (ImGui::MenuItem("Directional Light"))
			CreateDirectionalLightEntity();
		if (ImGui::MenuItem("Point Light"))
			CreatePointLightEntity();
		if (ImGui::MenuItem("Skybox"))
			CreateSkyboxEntity();
		if (ImGui::MenuItem("Water"))
			CreateWaterEntity();
		if (ImGui::MenuItem("Terrain"))
			CreateTerrainEntity();
		if (ImGui::MenuItem("Particle Emitter"))
			CreateParticleEmitterEntity();
		if (ImGui::MenuItem("Fog Volume"))
			CreateFogEntity();
		if (ImGui::MenuItem("Post Process Volume"))
			CreatePostProcessVolumeEntity();
		if (ImGui::MenuItem("Environment Probe"))
			CreateEnvironmentProbeEntity();
		if (ImGui::MenuItem("Circle"))
			CreateCircleEntity();
		if (ImGui::MenuItem("Physics Body"))
			CreatePhysicsEntity();
	}

	void EditorLayer::DrawToolbar()
	{
		ImGui::Begin("Toolbar", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

		const bool playing = m_SceneState == SceneState::Play;
		const bool simulating = m_SceneState == SceneState::Simulate;
		const bool runtimeActive = playing || simulating;
		ImGui::TextUnformatted("Create");
		ImGui::SameLine();
		BeginDisabledCompat(runtimeActive);
		if (ImGui::Button("+ Empty", ImVec2(90.0f, 0.0f)))
			CreateEntity("Empty Entity");
		ImGui::SameLine();
		if (ImGui::Button("+ Camera", ImVec2(90.0f, 0.0f)))
			CreateCameraEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Sprite", ImVec2(90.0f, 0.0f)))
			CreateSpriteEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Mesh", ImVec2(90.0f, 0.0f)))
			CreateMeshEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Circle", ImVec2(90.0f, 0.0f)))
			CreateCircleEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Physics", ImVec2(90.0f, 0.0f)))
			CreatePhysicsEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Dir Light", ImVec2(100.0f, 0.0f)))
			CreateDirectionalLightEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Water", ImVec2(90.0f, 0.0f)))
			CreateWaterEntity();
		ImGui::SameLine();
		if (ImGui::Button("+ Terrain", ImVec2(95.0f, 0.0f)))
			CreateTerrainEntity();
		EndDisabledCompat();

		ImGui::Separator();
		ImGui::TextUnformatted("Mode");
		ImGui::SameLine();
		const ImVec4 modeColor = playing
			? ImVec4(0.95f, 0.45f, 0.25f, 1.0f)
			: (simulating ? ImVec4(0.97f, 0.78f, 0.24f, 1.0f) : ImVec4(0.35f, 0.85f, 0.45f, 1.0f));
		const char* modeLabel = playing ? "Play" : (simulating ? "Simulate" : "Edit");
		ImGui::TextColored(modeColor, modeLabel);
		ImGui::SameLine();
		if (!runtimeActive)
		{
			if (ImGui::Button("Play", ImVec2(100.0f, 0.0f)))
				OnScenePlay();
			ImGui::SameLine();
			if (ImGui::Button("Simulate", ImVec2(100.0f, 0.0f)))
				OnSceneSimulate();
		}
		else if (ImGui::Button("Stop", ImVec2(100.0f, 0.0f)))
		{
			OnSceneStop();
		}

		ImGui::SameLine();
		BeginDisabledCompat(runtimeActive);
		if (ImGui::Button("Duplicate", ImVec2(100.0f, 0.0f)))
			OnDuplicateEntity();
		EndDisabledCompat();

		ImGui::End();
	}

	void EditorLayer::DrawStatusBar()
	{
		ImGui::Begin("Status", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

		const bool playing = m_SceneState == SceneState::Play;
		const bool simulating = m_SceneState == SceneState::Simulate;
		const auto stats = Hazel::Renderer2D::GetStats();
		const auto sceneLabel = GetSceneDisplayName();
		const auto projectLabel = Project::HasActive() ? Project::GetActive()->GetConfig().Name : "No Project";
		const auto featureSummary = SceneRenderExtensions::BuildFeatureSummary(m_EditorScene);
		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();

		ImGui::Text("Project: %s", projectLabel.c_str());
		ImGui::SameLine();
		ImGui::Text("| Scene: %s", sceneLabel.c_str());
		ImGui::SameLine();
		ImGui::Text("| State: %s", playing ? "Play" : (simulating ? "Simulate" : "Edit"));
		ImGui::SameLine();
		ImGui::Text("| Dirty: %s", m_SceneDirty ? "Yes" : "No");
		ImGui::SameLine();
		ImGui::Text("| Selected: %s", selectedEntity ? selectedEntity.GetName().c_str() : "None");
		ImGui::SameLine();
		ImGui::Text("| Asset: %s", m_ContentBrowserPanel.GetSelectedPath().empty() ? "None" : m_ContentBrowserPanel.GetSelectedPath().filename().string().c_str());
		ImGui::SameLine();
		ImGui::Text("| Draw Calls: %d", stats.DrawCalls);
		ImGui::SameLine();
		ImGui::Text("| Quads: %d", stats.QuadCount);
		ImGui::SameLine();
		ImGui::Text("| Feature Requests: %u", featureSummary.RequestCount);
		ImGui::SameLine();
		ImGui::Text("| Shadows: %s", featureSummary.HasShadows ? "On" : "Off");
		ImGui::SameLine();
		ImGui::Text("| Bloom: %s", featureSummary.HasBloom ? "On" : "Off");
		ImGui::SameLine();
		ImGui::Text("| Skybox: %s", featureSummary.HasSkybox ? "On" : "Off");
		ImGui::SameLine();
		ImGui::Text("| Water: %s", featureSummary.HasWater ? "On" : "Off");
		ImGui::SameLine();
		ImGui::Text("| Terrain: %s", featureSummary.HasTerrain ? "On" : "Off");
		ImGui::SameLine();
		ImGui::Text("| Particles: %s", featureSummary.HasParticles ? "On" : "Off");
		ImGui::SameLine();
		ImGui::Text("| Fog: %s", featureSummary.HasFog ? "On" : "Off");
		ImGui::SameLine();
		if (m_HasHoveredTerrainPoint)
			ImGui::Text("| Terrain Hit: %.2f, %.2f, %.2f", m_HoveredTerrainPoint.x, m_HoveredTerrainPoint.y, m_HoveredTerrainPoint.z);
		else
			ImGui::Text("| Terrain Hit: None");

		ImGui::End();
	}

	void EditorLayer::DrawSelectionOverlay()
	{
		if (m_SceneState != SceneState::Edit)
			return;

		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		if (!selectedEntity || !selectedEntity.HasComponent<TransformComponent>())
			return;

		const auto& tc = selectedEntity.GetComponent<TransformComponent>();
		const glm::mat4 transform = tc.GetTransform();

		const glm::mat4& cameraProjection = m_EditorCamera.GetProjection();
		const glm::mat4 cameraView = m_EditorCamera.GetViewMatrix();

		ImGuizmo::SetOrthographic(false);
		ImGuizmo::SetDrawlist();
		ImGuizmo::SetRect(ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, (float)ImGui::GetWindowWidth(), (float)ImGui::GetWindowHeight());
		ImGuizmo::DrawCubes(glm::value_ptr(cameraView), glm::value_ptr(cameraProjection), glm::value_ptr(transform), 1);

		const bool highlightAsRect = selectedEntity.HasComponent<SpriteRendererComponent>()
			|| selectedEntity.HasComponent<CircleRendererComponent>()
			|| selectedEntity.HasComponent<CameraComponent>()
			|| selectedEntity.HasComponent<MeshRendererComponent>();
		if (!highlightAsRect)
			return;

		const glm::vec4 localCorners[4] = {
			{ -0.5f, -0.5f, 0.0f, 1.0f },
			{  0.5f, -0.5f, 0.0f, 1.0f },
			{  0.5f,  0.5f, 0.0f, 1.0f },
			{ -0.5f,  0.5f, 0.0f, 1.0f }
		};

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		ImVec2 screenCorners[4];
		bool anyCornerVisible = false;

		for (int index = 0; index < 4; index++)
		{
			const glm::vec4 clip = cameraProjection * cameraView * transform * localCorners[index];
			if (clip.w <= 0.0f)
				return;

			const glm::vec3 ndc = glm::vec3(clip) / clip.w;
			screenCorners[index].x = m_ViewportBounds[0].x + ((ndc.x * 0.5f) + 0.5f) * m_ViewportSize.x;
			screenCorners[index].y = m_ViewportBounds[0].y + ((-ndc.y * 0.5f) + 0.5f) * m_ViewportSize.y;
			anyCornerVisible = anyCornerVisible || (ndc.x >= -1.15f && ndc.x <= 1.15f && ndc.y >= -1.15f && ndc.y <= 1.15f);
		}

		if (!anyCornerVisible)
			return;

		const ImU32 borderColor = IM_COL32(255, 184, 56, 255);
		const ImU32 glowColor = IM_COL32(255, 184, 56, 96);
		drawList->AddPolyline(screenCorners, 4, glowColor, true, 6.0f);
		drawList->AddPolyline(screenCorners, 4, borderColor, true, 2.5f);
	}

	void EditorLayer::SetupDefaultDockspace(ImGuiID dockspaceID) const
	{
		ImGui::DockBuilderRemoveNode(dockspaceID);
		ImGui::DockBuilderAddNode(dockspaceID, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockspaceID, ImGui::GetMainViewport()->Size);

		ImGuiID topNode = 0;
		ImGuiID leftNode = 0;
		ImGuiID centerNode = dockspaceID;
		ImGuiID bottomNode = 0;
		ImGuiID rightNode = 0;

		topNode = ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Up, 0.10f, nullptr, &centerNode);
		leftNode = ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Left, 0.24f, nullptr, &centerNode);
		rightNode = ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Right, 0.28f, nullptr, &centerNode);
		bottomNode = ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Down, 0.14f, nullptr, &centerNode);

		ImGui::DockBuilderDockWindow("Toolbar", topNode);
		ImGui::DockBuilderDockWindow("Scene Hierarchy", leftNode);
		ImGui::DockBuilderDockWindow("Properties", rightNode);
		ImGui::DockBuilderDockWindow("Viewport", centerNode);
		ImGui::DockBuilderDockWindow("Content Browser", bottomNode);
		ImGui::DockBuilderDockWindow("Status", bottomNode);

		ImGui::DockBuilderFinish(dockspaceID);
	}

	void EditorLayer::LoadProjectStartSceneOrDefault()
	{
		const auto startScenePath = GetStartSceneAbsolutePath();
		if (!startScenePath.empty() && std::filesystem::exists(startScenePath))
		{
			OpenScene(startScenePath);
			return;
		}

		const auto ensuredStartScenePath = EnsureProjectStartScene();
		if (!ensuredStartScenePath.empty() && std::filesystem::exists(ensuredStartScenePath))
		{
			OpenScene(ensuredStartScenePath);
			return;
		}

		auto fallbackScene = BuildDefaultSceneTemplate();
		SetEditorScene(fallbackScene);
		MarkSceneClean();
	}

	void EditorLayer::DrawViewportDropTarget()
	{
		if (!ImGui::BeginDragDropTarget())
			return;

		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM"))
		{
			const wchar_t* relativePath = (const wchar_t*)payload->Data;
			std::filesystem::path assetPath(relativePath);

			if (assetPath.extension() == ".hazel")
				OpenScene(Project::GetAssetFileSystemPath(assetPath));
			else if (IsTextureAssetPath(assetPath) && m_SceneState == SceneState::Edit)
				CreateSpriteEntity(assetPath.stem().string(), Project::GetAssetFileSystemPath(assetPath));
		}

		ImGui::EndDragDropTarget();
	}

	void EditorLayer::HandleContentBrowserAction(const ContentBrowserPanel::Action& action)
	{
		switch (action.Type)
		{
			case ContentBrowserPanel::ActionType::OpenScene:
			{
				if (!action.Path.empty())
					OpenScene(Project::GetAssetFileSystemPath(action.Path));
				break;
			}
			case ContentBrowserPanel::ActionType::CreateScene:
			{
				const auto scenePath = CreateSceneInDirectory(action.Path);
				if (!scenePath.empty())
				{
					OpenScene(scenePath);
					PushNotification("Created scene asset: " + scenePath.filename().string());
				}
				break;
			}
			case ContentBrowserPanel::ActionType::CreateFolder:
			{
				const auto folderPath = CreateFolderInDirectory(action.Path);
				if (!folderPath.empty())
					PushNotification("Created folder: " + folderPath.filename().string());
				break;
			}
			case ContentBrowserPanel::ActionType::DeletePath:
			{
				if (!action.Path.empty())
				{
					const auto absolutePath = Project::GetAssetFileSystemPath(action.Path);
					std::error_code pathEc;
					const bool deletingActiveScene = !m_EditorScenePath.empty() && std::filesystem::equivalent(absolutePath, m_EditorScenePath, pathEc);
					if (deletingActiveScene)
					{
						NewScene();
						MarkSceneDirty();
						PushNotification("Active scene was deleted. Switched to a new unsaved scene.");
					}

					std::error_code ec;
					std::filesystem::remove_all(absolutePath, ec);
					if (ec)
						HZ_WARN("Could not delete asset path {0}: {1}", absolutePath.string(), ec.message());
					else
					{
						ClearSceneAssetReferences(action.Path);
						ClearProjectAssetReferences(action.Path);
						m_ContentBrowserPanel.NotifyPathDeleted(action.Path);
						PushNotification("Deleted asset: " + absolutePath.filename().string());
					}
				}
				break;
			}
			case ContentBrowserPanel::ActionType::RenamePath:
			{
				if (RenameAssetPath(action.Path, action.DestinationPath))
					PushNotification("Renamed asset: " + action.Path.filename().string());
				break;
			}
			case ContentBrowserPanel::ActionType::DuplicatePath:
			{
				const auto duplicatedPath = DuplicateAssetPath(action.Path);
				if (!duplicatedPath.empty())
					PushNotification("Duplicated asset: " + duplicatedPath.filename().string());
				break;
			}
			case ContentBrowserPanel::ActionType::None:
			default:
				break;
		}
	}

	void EditorLayer::HandleSceneHierarchyAction(const SceneHierarchyPanel::Action& action)
	{
		if (action.Type == SceneHierarchyPanel::ActionType::None || !m_EditorScene)
			return;

		CommitSceneEditSession();

		switch (action.Type)
		{
			case SceneHierarchyPanel::ActionType::CreateEmptyEntity:
			{
				CreateEntity("Empty Entity");
				break;
			}
			case SceneHierarchyPanel::ActionType::DeleteEntity:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity)
				{
					CaptureUndoSnapshot();
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					if (m_SceneHierarchyPanel.DeleteSelectedEntity())
					{
						MarkSceneDirty();
						PushNotification("Deleted entity");
					}
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::DuplicateEntity:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity)
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					OnDuplicateEntity();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::FocusEntity:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity)
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					FocusSelectedEntity();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::RenameEntity:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && RenameEntity(entity, action.StringValue))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::ResetTransform:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && ResetEntityTransform(entity))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::AssignSpriteTexture:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && AssignSpriteTexture(entity, action.StringValue))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::ClearSpriteTexture:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && ClearSpriteTexture(entity))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::UpdateRenderFeatureBridge:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && UpdateRenderFeatureBridge(entity, action))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::UpdateMeshRenderer:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && UpdateMeshRenderer(entity, action))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			case SceneHierarchyPanel::ActionType::UpdateSkybox:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && UpdateSkybox(entity, action))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
				}
				break;
			}
			default:
			{
				Entity entity = m_EditorScene->GetEntityByUUID(action.TargetEntityID);
				if (entity && AddDefaultComponentToEntity(entity, action.Type))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
					PushNotification("Added component to: " + entity.GetName());
				}
				else if (entity && RemoveComponentFromEntity(entity, action.Type))
				{
					m_SceneHierarchyPanel.SetSelectedEntity(entity);
					MarkSceneDirty();
					PushNotification("Removed component from: " + entity.GetName());
				}
				break;
			}
		}
	}

	void EditorLayer::SetEditorScene(const std::shared_ptr<Scene>& scene, const std::filesystem::path& scenePath)
	{
		m_EditorScene = scene;
		m_EditorScenePath = scenePath;
		m_ActiveScene = m_EditorScene;
		m_SceneState = SceneState::Edit;
		m_ActiveScene->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);
		m_SceneHierarchyPanel.SetContext(m_ActiveScene);
		m_SceneHierarchyPanel.SetReadOnly(false);
		m_EditSessionActive = false;
		m_GizmoEditActive = false;

		if (!scenePath.empty() && Project::HasActive())
			SyncProjectStartScene(scenePath);
	}

	std::filesystem::path EditorLayer::GetProjectFilePath() const
	{
		if (!m_ProjectPath.empty())
			return m_ProjectPath;

		if (!Project::HasActive())
			return {};

		return Project::GetProjectDirectory() / (Project::GetActive()->GetConfig().Name + ".hproj");
	}

	std::filesystem::path EditorLayer::GetProjectScenePath(const std::filesystem::path& scenePath) const
	{
		if (!Project::HasActive() || scenePath.empty())
			return scenePath;

		const auto absoluteScenePath = std::filesystem::absolute(scenePath);
		const auto assetDirectory = std::filesystem::absolute(Project::GetAssetDirectory());
		const auto projectDirectory = std::filesystem::absolute(Project::GetProjectDirectory());
		std::error_code ec;
		auto assetRelativePath = std::filesystem::relative(absoluteScenePath, assetDirectory, ec);
		if (!ec && !assetRelativePath.empty() && !IsPathInsideDirectory(absoluteScenePath, projectDirectory))
			return absoluteScenePath.lexically_normal();
		if (!ec && !assetRelativePath.empty() && !StartsWithParentTraversal(assetRelativePath))
			return assetRelativePath.lexically_normal();

		auto relativePath = std::filesystem::relative(absoluteScenePath, projectDirectory, ec);
		if (!ec)
			return relativePath.lexically_normal();

		return absoluteScenePath.lexically_normal();
	}

	std::filesystem::path EditorLayer::GetStartSceneAbsolutePath() const
	{
		if (!Project::HasActive())
			return {};

		const auto& startScene = Project::GetActive()->GetConfig().StartScene;
		if (startScene.empty())
			return {};

		if (startScene.is_absolute())
			return startScene;

		const auto assetRelativePath = (Project::GetAssetDirectory() / startScene).lexically_normal();
		const auto projectRelativePath = (Project::GetProjectDirectory() / startScene).lexically_normal();
		const bool assetPathExists = std::filesystem::exists(assetRelativePath);
		const bool projectPathExists = std::filesystem::exists(projectRelativePath);

		if (assetPathExists && !projectPathExists)
			return assetRelativePath;
		if (projectPathExists && !assetPathExists)
			return projectRelativePath;

		return assetRelativePath;
	}

	bool EditorLayer::IsPathInsideDirectory(const std::filesystem::path& path, const std::filesystem::path& directory) const
	{
		if (path.empty() || directory.empty())
			return false;

		const auto absolutePath = std::filesystem::absolute(path).lexically_normal();
		const auto absoluteDirectory = std::filesystem::absolute(directory).lexically_normal();
		const auto relativePath = absolutePath.lexically_relative(absoluteDirectory);
		if (relativePath.empty())
			return absolutePath == absoluteDirectory;

		return !StartsWithParentTraversal(relativePath);
	}

	std::filesystem::path EditorLayer::GetAssetRelativePath(const std::filesystem::path& path) const
	{
		if (!Project::HasActive() || path.empty())
			return {};

		const auto absolutePath = std::filesystem::absolute(path).lexically_normal();
		const auto assetDirectory = std::filesystem::absolute(Project::GetAssetDirectory()).lexically_normal();
		if (!IsPathInsideDirectory(absolutePath, assetDirectory))
			return {};

		std::error_code ec;
		auto relativePath = std::filesystem::relative(absolutePath, assetDirectory, ec);
		if (ec)
			return {};

		return relativePath.lexically_normal();
	}

	std::filesystem::path EditorLayer::NormalizeAssetRelativePath(const std::filesystem::path& path, bool allowEmpty) const
	{
		if (!Project::HasActive())
			return allowEmpty && path.empty() ? std::filesystem::path{} : path.lexically_normal();

		if (path.empty())
			return allowEmpty ? std::filesystem::path{} : std::filesystem::path{};

		return Project::NormalizeAssetRelativePath(path);
	}

	std::filesystem::path EditorLayer::SanitizeSceneAssetPath(const std::filesystem::path& path)
	{
		if (path.empty())
			return {};

		const auto absolutePath = std::filesystem::absolute(path).lexically_normal();
		if (!Project::HasActive())
			return absolutePath;

		const auto relativeAssetPath = GetAssetRelativePath(absolutePath);
		if (relativeAssetPath.empty())
		{
			PushNotification("Scene files must live inside the active project's asset directory.");
			HZ_WARN("Rejected scene path outside asset directory: {0}", absolutePath.string());
			return {};
		}

		return Project::GetAssetFileSystemPath(relativeAssetPath);
	}

	void EditorLayer::SyncProjectStartScene(const std::filesystem::path& scenePath)
	{
		if (!Project::HasActive() || scenePath.empty())
			return;

		Project::GetActive()->GetConfig().StartScene = GetProjectScenePath(scenePath);
	}

	std::filesystem::path EditorLayer::CreateSceneInDirectory(const std::filesystem::path& relativeDirectory)
	{
		if (!Project::HasActive())
			return {};

		const auto normalizedDirectory = NormalizeAssetRelativePath(relativeDirectory, true);
		if (!relativeDirectory.empty() && normalizedDirectory.empty())
		{
			PushNotification("New scenes must be created inside the asset directory.");
			return {};
		}

		const auto absoluteDirectory = Project::GetAssetFileSystemPath(normalizedDirectory);
		std::error_code ec;
		std::filesystem::create_directories(absoluteDirectory, ec);
		if (ec)
		{
			HZ_WARN("Could not create scene directory {0}: {1}", absoluteDirectory.string(), ec.message());
			return {};
		}

		std::filesystem::path scenePath;
		for (uint32_t index = 1; index < 512; index++)
		{
			const auto candidateName = index == 1 ? "NewScene.hazel" : "NewScene" + std::to_string(index) + ".hazel";
			const auto candidatePath = absoluteDirectory / candidateName;
			if (!std::filesystem::exists(candidatePath))
			{
				scenePath = candidatePath;
				break;
			}
		}

		if (scenePath.empty())
			return {};

		NewScene();
		SerializeScene(m_EditorScene, scenePath);
		SetEditorScene(m_EditorScene, scenePath);
		SaveProject();
		MarkSceneClean();
		return scenePath;
	}

	std::filesystem::path EditorLayer::CreateFolderInDirectory(const std::filesystem::path& relativeDirectory)
	{
		if (!Project::HasActive())
			return {};

		const auto normalizedDirectory = NormalizeAssetRelativePath(relativeDirectory, true);
		if (!relativeDirectory.empty() && normalizedDirectory.empty())
		{
			PushNotification("Folders must be created inside the asset directory.");
			return {};
		}

		const auto absoluteDirectory = Project::GetAssetFileSystemPath(normalizedDirectory);
		std::error_code ec;
		std::filesystem::create_directories(absoluteDirectory, ec);
		if (ec)
		{
			HZ_WARN("Could not create folder {0}: {1}", absoluteDirectory.string(), ec.message());
			return {};
		}

		m_ContentBrowserPanel.NotifyPathCreated(normalizedDirectory);
		return absoluteDirectory;
	}

	std::filesystem::path EditorLayer::DuplicateAssetPath(const std::filesystem::path& relativePath)
	{
		if (!Project::HasActive() || relativePath.empty())
			return {};

		const auto normalizedRelativePath = NormalizeAssetRelativePath(relativePath);
		if (normalizedRelativePath.empty())
			return {};

		const auto absolutePath = Project::GetAssetFileSystemPath(normalizedRelativePath);
		if (!std::filesystem::exists(absolutePath))
			return {};

		const auto duplicateAbsolutePath = GetAvailableDuplicatePath(absolutePath);
		if (duplicateAbsolutePath.empty())
			return {};

		std::error_code ec;
		if (std::filesystem::is_directory(absolutePath))
			std::filesystem::copy(absolutePath, duplicateAbsolutePath, std::filesystem::copy_options::recursive, ec);
		else
			std::filesystem::copy_file(absolutePath, duplicateAbsolutePath, std::filesystem::copy_options::none, ec);

		if (ec)
		{
			HZ_WARN("Could not duplicate asset path {0}: {1}", absolutePath.string(), ec.message());
			return {};
		}

		const auto duplicateRelativePath = std::filesystem::relative(duplicateAbsolutePath, Project::GetAssetDirectory());
		m_ContentBrowserPanel.NotifyPathCreated(duplicateRelativePath);
		return duplicateAbsolutePath;
	}

	bool EditorLayer::RenameAssetPath(const std::filesystem::path& oldRelativePath, const std::filesystem::path& requestedRelativePath)
	{
		if (!Project::HasActive() || oldRelativePath.empty() || requestedRelativePath.empty())
			return false;

		const auto normalizedOldRelativePath = NormalizeAssetRelativePath(oldRelativePath);
		if (normalizedOldRelativePath.empty())
			return false;

		const auto oldAbsolutePath = Project::GetAssetFileSystemPath(normalizedOldRelativePath);
		if (!std::filesystem::exists(oldAbsolutePath))
			return false;

		std::filesystem::path finalRelativePath = NormalizeAssetRelativePath(requestedRelativePath);
		if (finalRelativePath.empty())
		{
			PushNotification("Assets cannot be renamed outside the asset directory.");
			return false;
		}

		if (oldAbsolutePath.has_extension() && requestedRelativePath.extension().empty())
			finalRelativePath.replace_extension(oldAbsolutePath.extension());

		const auto targetAbsolutePath = Project::GetAssetFileSystemPath(finalRelativePath);
		if (oldAbsolutePath == targetAbsolutePath)
			return true;

		std::error_code directoryEc;
		std::filesystem::create_directories(targetAbsolutePath.parent_path(), directoryEc);
		if (directoryEc)
		{
			HZ_WARN("Could not prepare rename target path {0}: {1}", targetAbsolutePath.string(), directoryEc.message());
			return false;
		}

		std::error_code ec;
		std::filesystem::rename(oldAbsolutePath, targetAbsolutePath, ec);
		if (ec)
		{
			HZ_WARN("Could not rename asset path {0} to {1}: {2}", oldAbsolutePath.string(), targetAbsolutePath.string(), ec.message());
			return false;
		}

		if (!m_EditorScenePath.empty())
		{
			std::error_code pathEc;
			if (std::filesystem::equivalent(oldAbsolutePath, m_EditorScenePath, pathEc))
				m_EditorScenePath = targetAbsolutePath;
		}

		RepathSceneAssetReferences(normalizedOldRelativePath, finalRelativePath);
		RepathProjectAssetReferences(normalizedOldRelativePath, finalRelativePath);

		m_ContentBrowserPanel.NotifyPathRenamed(normalizedOldRelativePath, finalRelativePath);
		SaveProject();
		return true;
	}

	void EditorLayer::RepathSceneAssetReferences(const std::filesystem::path& oldRelativePath, const std::filesystem::path& newRelativePath)
	{
		if (!m_EditorScene || oldRelativePath.empty() || newRelativePath.empty())
			return;

		const std::string oldReference = NormalizeAssetReference(oldRelativePath);
		const std::string newReference = NormalizeAssetReference(newRelativePath);
		if (oldReference.empty() || newReference.empty() || oldReference == newReference)
			return;

		m_EditorScene->m_Registry.view<SpriteRendererComponent>().each([&](auto, auto& sprite)
		{
			if (sprite.Texture && AssetReferenceMatches(sprite.Texture->GetPath(), oldRelativePath))
				sprite.Texture = Texture2D::Create(Project::GetAssetFileSystemPath(newRelativePath).string());
		});

		m_EditorScene->m_Registry.view<MeshRendererComponent>().each([&](auto, auto& mesh)
		{
			if (AssetReferenceMatches(mesh.MeshAsset, oldRelativePath))
				mesh.MeshAsset = newReference;
			if (AssetReferenceMatches(mesh.MaterialAsset, oldRelativePath))
				mesh.MaterialAsset = newReference;
		});

		m_EditorScene->m_Registry.view<SkyboxComponent>().each([&](auto, auto& skybox)
		{
			if (AssetReferenceMatches(skybox.CubemapAsset, oldRelativePath))
				skybox.CubemapAsset = newReference;
		});

		m_EditorScene->m_Registry.view<MeshRendererComponent>().each([&](auto, auto& mesh)
		{
			if (AssetReferenceMatches(mesh.AlbedoTextureAsset, oldRelativePath))
				mesh.AlbedoTextureAsset = newReference;
			if (AssetReferenceMatches(mesh.NormalTextureAsset, oldRelativePath))
				mesh.NormalTextureAsset = newReference;
			if (AssetReferenceMatches(mesh.SpecularTextureAsset, oldRelativePath))
				mesh.SpecularTextureAsset = newReference;
			if (AssetReferenceMatches(mesh.EnvironmentMapAsset, oldRelativePath))
				mesh.EnvironmentMapAsset = newReference;
		});

		m_EditorScene->m_Registry.view<WaterComponent>().each([&](auto, auto& water)
		{
			if (AssetReferenceMatches(water.DUDVMapAsset, oldRelativePath))
				water.DUDVMapAsset = newReference;
			if (AssetReferenceMatches(water.NormalMapAsset, oldRelativePath))
				water.NormalMapAsset = newReference;
		});

		m_EditorScene->m_Registry.view<TerrainComponent>().each([&](auto, auto& terrain)
		{
			if (AssetReferenceMatches(terrain.HeightmapAsset, oldRelativePath))
				terrain.HeightmapAsset = newReference;
			if (AssetReferenceMatches(terrain.BlendMapAsset, oldRelativePath))
				terrain.BlendMapAsset = newReference;
			if (AssetReferenceMatches(terrain.BackgroundTextureAsset, oldRelativePath))
				terrain.BackgroundTextureAsset = newReference;
			if (AssetReferenceMatches(terrain.RTextureAsset, oldRelativePath))
				terrain.RTextureAsset = newReference;
			if (AssetReferenceMatches(terrain.GTextureAsset, oldRelativePath))
				terrain.GTextureAsset = newReference;
			if (AssetReferenceMatches(terrain.BTextureAsset, oldRelativePath))
				terrain.BTextureAsset = newReference;
		});

		m_EditorScene->m_Registry.view<ParticleEmitterComponent>().each([&](auto, auto& emitter)
		{
			if (AssetReferenceMatches(emitter.TextureAsset, oldRelativePath))
				emitter.TextureAsset = newReference;
		});

		m_EditorScene->m_Registry.view<EnvironmentProbeComponent>().each([&](auto, auto& probe)
		{
			if (AssetReferenceMatches(probe.CubemapAsset, oldRelativePath))
				probe.CubemapAsset = newReference;
		});

		MarkSceneDirty();
	}

	void EditorLayer::ClearSceneAssetReferences(const std::filesystem::path& relativePath)
	{
		if (!m_EditorScene || relativePath.empty())
			return;

		m_EditorScene->m_Registry.view<SpriteRendererComponent>().each([&](auto, auto& sprite)
		{
			if (sprite.Texture && AssetReferenceMatches(sprite.Texture->GetPath(), relativePath))
				sprite.Texture.reset();
		});

		m_EditorScene->m_Registry.view<MeshRendererComponent>().each([&](auto, auto& mesh)
		{
			if (AssetReferenceMatches(mesh.MeshAsset, relativePath))
				mesh.MeshAsset.clear();
			if (AssetReferenceMatches(mesh.MaterialAsset, relativePath))
				mesh.MaterialAsset.clear();
		});

		m_EditorScene->m_Registry.view<SkyboxComponent>().each([&](auto, auto& skybox)
		{
			if (AssetReferenceMatches(skybox.CubemapAsset, relativePath))
				skybox.CubemapAsset.clear();
		});

		m_EditorScene->m_Registry.view<MeshRendererComponent>().each([&](auto, auto& mesh)
		{
			if (AssetReferenceMatches(mesh.AlbedoTextureAsset, relativePath))
				mesh.AlbedoTextureAsset.clear();
			if (AssetReferenceMatches(mesh.NormalTextureAsset, relativePath))
				mesh.NormalTextureAsset.clear();
			if (AssetReferenceMatches(mesh.SpecularTextureAsset, relativePath))
				mesh.SpecularTextureAsset.clear();
			if (AssetReferenceMatches(mesh.EnvironmentMapAsset, relativePath))
				mesh.EnvironmentMapAsset.clear();
		});

		m_EditorScene->m_Registry.view<WaterComponent>().each([&](auto, auto& water)
		{
			if (AssetReferenceMatches(water.DUDVMapAsset, relativePath))
				water.DUDVMapAsset.clear();
			if (AssetReferenceMatches(water.NormalMapAsset, relativePath))
				water.NormalMapAsset.clear();
		});

		m_EditorScene->m_Registry.view<TerrainComponent>().each([&](auto, auto& terrain)
		{
			if (AssetReferenceMatches(terrain.HeightmapAsset, relativePath))
				terrain.HeightmapAsset.clear();
			if (AssetReferenceMatches(terrain.BlendMapAsset, relativePath))
				terrain.BlendMapAsset.clear();
			if (AssetReferenceMatches(terrain.BackgroundTextureAsset, relativePath))
				terrain.BackgroundTextureAsset.clear();
			if (AssetReferenceMatches(terrain.RTextureAsset, relativePath))
				terrain.RTextureAsset.clear();
			if (AssetReferenceMatches(terrain.GTextureAsset, relativePath))
				terrain.GTextureAsset.clear();
			if (AssetReferenceMatches(terrain.BTextureAsset, relativePath))
				terrain.BTextureAsset.clear();
		});

		m_EditorScene->m_Registry.view<ParticleEmitterComponent>().each([&](auto, auto& emitter)
		{
			if (AssetReferenceMatches(emitter.TextureAsset, relativePath))
				emitter.TextureAsset.clear();
		});

		m_EditorScene->m_Registry.view<EnvironmentProbeComponent>().each([&](auto, auto& probe)
		{
			if (AssetReferenceMatches(probe.CubemapAsset, relativePath))
				probe.CubemapAsset.clear();
		});

		MarkSceneDirty();
	}

	void EditorLayer::RepathProjectAssetReferences(const std::filesystem::path& oldRelativePath, const std::filesystem::path& newRelativePath)
	{
		if (!Project::HasActive() || oldRelativePath.empty() || newRelativePath.empty())
			return;

		auto& config = Project::GetActive()->GetConfig();
		const auto updatedStartScene = RewriteRelativePathPrefix(config.StartScene, oldRelativePath, newRelativePath);
		if (!updatedStartScene.empty() && updatedStartScene != config.StartScene)
			config.StartScene = updatedStartScene;

		const auto updatedScriptModule = RewriteRelativePathPrefix(config.ScriptModulePath, oldRelativePath, newRelativePath);
		if (!updatedScriptModule.empty() && updatedScriptModule != config.ScriptModulePath)
			config.ScriptModulePath = updatedScriptModule;
	}

	void EditorLayer::ClearProjectAssetReferences(const std::filesystem::path& relativePath)
	{
		if (!Project::HasActive() || relativePath.empty())
			return;

		auto& config = Project::GetActive()->GetConfig();
		if (AssetReferenceMatches(config.StartScene.generic_string(), relativePath))
			config.StartScene.clear();

		if (AssetReferenceMatches(config.ScriptModulePath.generic_string(), relativePath))
			config.ScriptModulePath.clear();
	}

	std::filesystem::path EditorLayer::RewriteRelativePathPrefix(const std::filesystem::path& value, const std::filesystem::path& oldPrefix, const std::filesystem::path& newPrefix)
	{
		if (value.empty() || oldPrefix.empty() || newPrefix.empty())
			return {};

		const auto normalizedValue = value.lexically_normal();
		const auto normalizedOldPrefix = oldPrefix.lexically_normal();
		const auto normalizedNewPrefix = newPrefix.lexically_normal();
		if (normalizedValue == normalizedOldPrefix)
			return normalizedNewPrefix;

		const auto tail = normalizedValue.lexically_relative(normalizedOldPrefix);
		if (tail.empty() || StartsWithParentTraversal(tail))
			return {};

		return (normalizedNewPrefix / tail).lexically_normal();
	}

	std::string EditorLayer::NormalizeAssetReference(const std::filesystem::path& assetPath)
	{
		if (assetPath.empty())
			return {};

		if (Project::HasActive())
		{
			const auto absolutePath = assetPath.is_absolute() ? assetPath.lexically_normal() : Project::GetAssetFileSystemPath(assetPath).lexically_normal();
			std::error_code ec;
			const auto relativePath = std::filesystem::relative(absolutePath, Project::GetAssetDirectory(), ec);
			if (!ec)
				return relativePath.generic_string();
		}

		return assetPath.lexically_normal().generic_string();
	}

	bool EditorLayer::AssetReferenceMatches(const std::string& reference, const std::filesystem::path& relativePath)
	{
		if (reference.empty() || relativePath.empty())
			return false;

		const auto normalizedReference = std::filesystem::path(reference).lexically_normal();
		const auto normalizedRelative = relativePath.lexically_normal();
		if (normalizedReference == normalizedRelative)
			return true;

		if (Project::HasActive())
		{
			const auto absoluteReference = normalizedReference.is_absolute() ? normalizedReference : Project::GetAssetFileSystemPath(normalizedReference);
			const auto absoluteRelative = Project::GetAssetFileSystemPath(normalizedRelative);
			return absoluteReference.lexically_normal() == absoluteRelative.lexically_normal();
		}

		return false;
	}

	bool EditorLayer::AddDefaultComponentToEntity(Entity entity, SceneHierarchyPanel::ActionType actionType)
	{
		if (!entity)
			return false;

		CaptureUndoSnapshot();

		switch (actionType)
		{
			case SceneHierarchyPanel::ActionType::AddCameraComponent:
			{
				if (entity.HasComponent<CameraComponent>())
					return false;
				auto& camera = entity.AddComponent<CameraComponent>();
				camera.Primary = !m_EditorScene->GetPrimaryCameraEntity();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddScriptComponent:
			{
				if (entity.HasComponent<ScriptComponent>())
					return false;
				entity.AddComponent<ScriptComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddSpriteRendererComponent:
			{
				if (entity.HasComponent<SpriteRendererComponent>())
					return false;
				entity.AddComponent<SpriteRendererComponent>(glm::vec4{ 1.0f });
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddCircleRendererComponent:
			{
				if (entity.HasComponent<CircleRendererComponent>())
					return false;
				entity.AddComponent<CircleRendererComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddMeshRendererComponent:
			{
				if (entity.HasComponent<MeshRendererComponent>())
					return false;
				entity.AddComponent<MeshRendererComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddDirectionalLightComponent:
			{
				if (entity.HasComponent<DirectionalLightComponent>())
					return false;
				entity.AddComponent<DirectionalLightComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddPointLightComponent:
			{
				if (entity.HasComponent<PointLightComponent>())
					return false;
				entity.AddComponent<PointLightComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddSkyboxComponent:
			{
				if (entity.HasComponent<SkyboxComponent>())
					return false;
				entity.AddComponent<SkyboxComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddWaterComponent:
			{
				if (entity.HasComponent<WaterComponent>())
					return false;
				entity.AddComponent<WaterComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddTerrainComponent:
			{
				if (entity.HasComponent<TerrainComponent>())
					return false;
				entity.AddComponent<TerrainComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddParticleEmitterComponent:
			{
				if (entity.HasComponent<ParticleEmitterComponent>())
					return false;
				entity.AddComponent<ParticleEmitterComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddFogComponent:
			{
				if (entity.HasComponent<FogComponent>())
					return false;
				entity.AddComponent<FogComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddPostProcessVolumeComponent:
			{
				if (entity.HasComponent<PostProcessVolumeComponent>())
					return false;
				entity.AddComponent<PostProcessVolumeComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddEnvironmentProbeComponent:
			{
				if (entity.HasComponent<EnvironmentProbeComponent>())
					return false;
				entity.AddComponent<EnvironmentProbeComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddRigidbody2DComponent:
			{
				if (entity.HasComponent<Rigidbody2DComponent>())
					return false;
				entity.AddComponent<Rigidbody2DComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddBoxCollider2DComponent:
			{
				if (entity.HasComponent<BoxCollider2DComponent>())
					return false;
				entity.AddComponent<BoxCollider2DComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddCircleCollider2DComponent:
			{
				if (entity.HasComponent<CircleCollider2DComponent>())
					return false;
				entity.AddComponent<CircleCollider2DComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::AddRenderFeatureBridgeComponent:
			{
				if (entity.HasComponent<RenderFeatureBridgeComponent>())
					return false;
				entity.AddComponent<RenderFeatureBridgeComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveCameraComponent:
			case SceneHierarchyPanel::ActionType::RemoveScriptComponent:
			case SceneHierarchyPanel::ActionType::RemoveSpriteRendererComponent:
			case SceneHierarchyPanel::ActionType::RemoveCircleRendererComponent:
			case SceneHierarchyPanel::ActionType::RemoveMeshRendererComponent:
			case SceneHierarchyPanel::ActionType::RemoveDirectionalLightComponent:
			case SceneHierarchyPanel::ActionType::RemovePointLightComponent:
			case SceneHierarchyPanel::ActionType::RemoveSkyboxComponent:
			case SceneHierarchyPanel::ActionType::RemoveWaterComponent:
			case SceneHierarchyPanel::ActionType::RemoveTerrainComponent:
			case SceneHierarchyPanel::ActionType::RemoveParticleEmitterComponent:
			case SceneHierarchyPanel::ActionType::RemoveFogComponent:
			case SceneHierarchyPanel::ActionType::RemovePostProcessVolumeComponent:
			case SceneHierarchyPanel::ActionType::RemoveEnvironmentProbeComponent:
			case SceneHierarchyPanel::ActionType::RemoveRigidbody2DComponent:
			case SceneHierarchyPanel::ActionType::RemoveBoxCollider2DComponent:
			case SceneHierarchyPanel::ActionType::RemoveCircleCollider2DComponent:
			case SceneHierarchyPanel::ActionType::RemoveRenderFeatureBridgeComponent:
			case SceneHierarchyPanel::ActionType::None:
			case SceneHierarchyPanel::ActionType::CreateEmptyEntity:
			case SceneHierarchyPanel::ActionType::DeleteEntity:
			case SceneHierarchyPanel::ActionType::DuplicateEntity:
			case SceneHierarchyPanel::ActionType::FocusEntity:
			default:
				return false;
		}
	}

	bool EditorLayer::RemoveComponentFromEntity(Entity entity, SceneHierarchyPanel::ActionType actionType)
	{
		if (!entity)
			return false;

		CaptureUndoSnapshot();

		switch (actionType)
		{
			case SceneHierarchyPanel::ActionType::RemoveCameraComponent:
			{
				if (!entity.HasComponent<CameraComponent>())
					return false;
				entity.RemoveComponent<CameraComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveScriptComponent:
			{
				if (!entity.HasComponent<ScriptComponent>())
					return false;
				entity.RemoveComponent<ScriptComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveSpriteRendererComponent:
			{
				if (!entity.HasComponent<SpriteRendererComponent>())
					return false;
				entity.RemoveComponent<SpriteRendererComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveCircleRendererComponent:
			{
				if (!entity.HasComponent<CircleRendererComponent>())
					return false;
				entity.RemoveComponent<CircleRendererComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveMeshRendererComponent:
			{
				if (!entity.HasComponent<MeshRendererComponent>())
					return false;
				entity.RemoveComponent<MeshRendererComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveDirectionalLightComponent:
			{
				if (!entity.HasComponent<DirectionalLightComponent>())
					return false;
				entity.RemoveComponent<DirectionalLightComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemovePointLightComponent:
			{
				if (!entity.HasComponent<PointLightComponent>())
					return false;
				entity.RemoveComponent<PointLightComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveSkyboxComponent:
			{
				if (!entity.HasComponent<SkyboxComponent>())
					return false;
				entity.RemoveComponent<SkyboxComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveWaterComponent:
			{
				if (!entity.HasComponent<WaterComponent>())
					return false;
				entity.RemoveComponent<WaterComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveTerrainComponent:
			{
				if (!entity.HasComponent<TerrainComponent>())
					return false;
				entity.RemoveComponent<TerrainComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveParticleEmitterComponent:
			{
				if (!entity.HasComponent<ParticleEmitterComponent>())
					return false;
				entity.RemoveComponent<ParticleEmitterComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveFogComponent:
			{
				if (!entity.HasComponent<FogComponent>())
					return false;
				entity.RemoveComponent<FogComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemovePostProcessVolumeComponent:
			{
				if (!entity.HasComponent<PostProcessVolumeComponent>())
					return false;
				entity.RemoveComponent<PostProcessVolumeComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveEnvironmentProbeComponent:
			{
				if (!entity.HasComponent<EnvironmentProbeComponent>())
					return false;
				entity.RemoveComponent<EnvironmentProbeComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveRigidbody2DComponent:
			{
				if (!entity.HasComponent<Rigidbody2DComponent>())
					return false;
				entity.RemoveComponent<Rigidbody2DComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveBoxCollider2DComponent:
			{
				if (!entity.HasComponent<BoxCollider2DComponent>())
					return false;
				entity.RemoveComponent<BoxCollider2DComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveCircleCollider2DComponent:
			{
				if (!entity.HasComponent<CircleCollider2DComponent>())
					return false;
				entity.RemoveComponent<CircleCollider2DComponent>();
				return true;
			}
			case SceneHierarchyPanel::ActionType::RemoveRenderFeatureBridgeComponent:
			{
				if (!entity.HasComponent<RenderFeatureBridgeComponent>())
					return false;
				entity.RemoveComponent<RenderFeatureBridgeComponent>();
				return true;
			}
			default:
				return false;
		}
	}

	bool EditorLayer::RenameEntity(Entity entity, const std::string& newName)
	{
		if (!entity || !entity.HasComponent<TagComponent>())
			return false;

		const std::string trimmedName = newName.empty() ? std::string("Entity") : newName;
		auto& tag = entity.GetComponent<TagComponent>().Tag;
		if (tag == trimmedName)
			return false;

		CaptureUndoSnapshot();
		tag = trimmedName;
		PushNotification("Renamed entity: " + trimmedName);
		return true;
	}

	bool EditorLayer::ResetEntityTransform(Entity entity)
	{
		if (!entity || !entity.HasComponent<TransformComponent>())
			return false;

		auto& transform = entity.GetComponent<TransformComponent>();
		const bool alreadyDefault = transform.Translation == glm::vec3(0.0f)
			&& transform.Rotation == glm::vec3(0.0f)
			&& transform.Scale == glm::vec3(1.0f);
		if (alreadyDefault)
			return false;

		CaptureUndoSnapshot();
		transform.Translation = { 0.0f, 0.0f, 0.0f };
		transform.Rotation = { 0.0f, 0.0f, 0.0f };
		transform.Scale = { 1.0f, 1.0f, 1.0f };
		PushNotification("Reset transform: " + entity.GetName());
		return true;
	}

	bool EditorLayer::AssignSpriteTexture(Entity entity, const std::filesystem::path& relativeTexturePath)
	{
		if (!entity || !entity.HasComponent<SpriteRendererComponent>() || relativeTexturePath.empty())
			return false;

		const auto absoluteTexturePath = Project::GetAssetFileSystemPath(relativeTexturePath);
		if (!std::filesystem::exists(absoluteTexturePath))
			return false;

		auto texture = Texture2D::Create(absoluteTexturePath.string());
		if (!texture)
			return false;

		auto& sprite = entity.GetComponent<SpriteRendererComponent>();
		if (sprite.Texture && sprite.Texture->GetPath() == texture->GetPath())
			return false;

		CaptureUndoSnapshot();
		sprite.Texture = texture;
		PushNotification("Assigned texture: " + relativeTexturePath.filename().string());
		return true;
	}

	bool EditorLayer::ClearSpriteTexture(Entity entity)
	{
		if (!entity || !entity.HasComponent<SpriteRendererComponent>())
			return false;

		auto& sprite = entity.GetComponent<SpriteRendererComponent>();
		if (!sprite.Texture)
			return false;

		CaptureUndoSnapshot();
		sprite.Texture.reset();
		PushNotification("Cleared texture: " + entity.GetName());
		return true;
	}

	bool EditorLayer::UpdateMeshRenderer(Entity entity, const SceneHierarchyPanel::Action& action)
	{
		if (!entity || !entity.HasComponent<MeshRendererComponent>())
			return false;

		auto& mesh = entity.GetComponent<MeshRendererComponent>();
		const std::string meshAsset = NormalizeAssetReference(action.StringValue);
		const std::string materialAsset = NormalizeAssetReference(action.SecondaryStringValue);
		const std::string albedoTextureAsset = NormalizeAssetReference(action.TertiaryStringValue);
		const std::string normalTextureAsset = NormalizeAssetReference(action.QuaternaryStringValue);
		const std::string specularTextureAsset = NormalizeAssetReference(action.QuintaryStringValue);
		const bool changed = mesh.MeshAsset != meshAsset
			|| mesh.MaterialAsset != materialAsset
			|| mesh.AlbedoTextureAsset != albedoTextureAsset
			|| mesh.NormalTextureAsset != normalTextureAsset
			|| mesh.SpecularTextureAsset != specularTextureAsset
			|| mesh.TintColor != action.ColorValue
			|| mesh.Transparent != action.BoolValues[2]
			|| mesh.FakeLighting != action.BoolValues[3]
			|| mesh.UseTexture != action.BoolValues[4]
			|| mesh.UseNormalMap != action.BoolValues[5]
			|| mesh.UseSpecularMap != action.BoolValues[6]
			|| mesh.Reflectivity != action.SecondaryFloatValue
			|| mesh.ShineDamper != action.TertiaryFloatValue
			|| mesh.EnvironmentStrength != action.QuaternaryFloatValue
			|| mesh.CastShadows != action.BoolValues[0]
			|| mesh.ReceiveShadows != action.BoolValues[1];
		if (!changed)
			return false;

		CaptureUndoSnapshot();
		mesh.MeshAsset = meshAsset;
		mesh.MaterialAsset = materialAsset;
		mesh.AlbedoTextureAsset = albedoTextureAsset;
		mesh.NormalTextureAsset = normalTextureAsset;
		mesh.SpecularTextureAsset = specularTextureAsset;
		mesh.TintColor = action.ColorValue;
		mesh.Transparent = action.BoolValues[2];
		mesh.FakeLighting = action.BoolValues[3];
		mesh.UseTexture = action.BoolValues[4];
		mesh.UseNormalMap = action.BoolValues[5];
		mesh.UseSpecularMap = action.BoolValues[6];
		mesh.Reflectivity = action.SecondaryFloatValue;
		mesh.ShineDamper = action.TertiaryFloatValue;
		mesh.EnvironmentStrength = action.QuaternaryFloatValue;
		mesh.CastShadows = action.BoolValues[0];
		mesh.ReceiveShadows = action.BoolValues[1];
		PushNotification("Updated mesh renderer: " + entity.GetName());
		return true;
	}

	bool EditorLayer::UpdateSkybox(Entity entity, const SceneHierarchyPanel::Action& action)
	{
		if (!entity || !entity.HasComponent<SkyboxComponent>())
			return false;

		auto& skybox = entity.GetComponent<SkyboxComponent>();
		const std::string cubemapAsset = NormalizeAssetReference(action.StringValue);
		const bool changed = skybox.CubemapAsset != cubemapAsset
			|| skybox.Exposure != action.FloatValue
			|| skybox.Rotation != action.SecondaryFloatValue
			|| skybox.DayNightBlend != action.TertiaryFloatValue;
		if (!changed)
			return false;

		CaptureUndoSnapshot();
		skybox.CubemapAsset = cubemapAsset;
		skybox.Exposure = action.FloatValue;
		skybox.Rotation = action.SecondaryFloatValue;
		skybox.DayNightBlend = action.TertiaryFloatValue;
		PushNotification("Updated skybox: " + entity.GetName());
		return true;
	}

	bool EditorLayer::UpdateRenderFeatureBridge(Entity entity, const SceneHierarchyPanel::Action& action)
	{
		if (!entity || !entity.HasComponent<RenderFeatureBridgeComponent>())
			return false;

		auto& bridge = entity.GetComponent<RenderFeatureBridgeComponent>();
		const std::string profile = action.StringValue.empty() ? std::string("None") : action.StringValue;
		const bool changed = bridge.EnableShadows != action.BoolValues[0]
			|| bridge.EnableBloom != action.BoolValues[1]
			|| bridge.EnableSkybox != action.BoolValues[2]
			|| bridge.EnableWater != action.BoolValues[3]
			|| bridge.EnableFog != (action.SecondaryFloatValue > 0.5f)
			|| bridge.EnableTerrain != (action.TertiaryFloatValue > 0.5f)
			|| bridge.EnableParticles != (action.QuaternaryFloatValue > 0.5f)
			|| bridge.EnableEnvironment != (action.IntValue != 0)
			|| bridge.ExternalProfile != profile;
		if (!changed)
			return false;

		CaptureUndoSnapshot();
		bridge.EnableShadows = action.BoolValues[0];
		bridge.EnableBloom = action.BoolValues[1];
		bridge.EnableSkybox = action.BoolValues[2];
		bridge.EnableWater = action.BoolValues[3];
		bridge.EnableFog = action.SecondaryFloatValue > 0.5f;
		bridge.EnableTerrain = action.TertiaryFloatValue > 0.5f;
		bridge.EnableParticles = action.QuaternaryFloatValue > 0.5f;
		bridge.EnableEnvironment = action.IntValue != 0;
		bridge.ExternalProfile = profile;
		PushNotification("Updated render bridge: " + entity.GetName());
		return true;
	}

	void EditorLayer::RefreshScriptEngine()
	{
		if (!Project::HasActive())
		{
			if (ScriptEngine::IsInitialized())
				ScriptEngine::Shutdown();
			return;
		}

		auto& config = Project::GetActive()->GetConfig();
		const std::filesystem::path candidateScriptModule = Project::GetAssetFileSystemPath(config.ScriptModulePath);
		if (!std::filesystem::exists(candidateScriptModule))
		{
			const std::filesystem::path fallbackScriptModule = Project::GetAssetFileSystemPath("Scripts/Binaries/Sandbox.dll");
			if (std::filesystem::exists(fallbackScriptModule))
				config.ScriptModulePath = Project::NormalizeAssetRelativePath("Scripts/Binaries/Sandbox.dll");
		}

		if (ScriptEngine::IsInitialized())
			ScriptEngine::Shutdown();

		ScriptEngine::Init();

		if (!ScriptEngine::IsAssemblyLoaded())
		{
			const auto scriptModulePath = Project::GetAssetFileSystemPath(config.ScriptModulePath);
			HZ_WARN("Script runtime not available. Expected module at {0}", scriptModulePath.string());
		}
	}

	bool EditorLayer::ReloadScriptAssembly()
	{
		if (!ScriptEngine::IsInitialized())
			RefreshScriptEngine();

		if (!ScriptEngine::IsInitialized() || !ScriptEngine::IsAssemblyLoaded())
		{
			PushNotification("Script reload unavailable: script module is not loaded.");
			return false;
		}

		if (!ScriptEngine::ReloadAssembly())
		{
			PushNotification("Script reload failed.");
			return false;
		}

		PushNotification("Reloaded script assembly.");
		return true;
	}

	std::filesystem::path EditorLayer::GetAssetPath(const std::filesystem::path& relativePath) const
	{
		if (Project::HasActive())
			return Project::GetAssetFileSystemPath(relativePath);

		return std::filesystem::current_path() / "Hazelnut" / "assets" / relativePath;
	}

	std::shared_ptr<Scene> EditorLayer::BuildDefaultSceneTemplate() const
	{
		auto scene = std::make_shared<Scene>();
		scene->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);

		auto camera = scene->CreateEntity("Main Camera");
		auto& cameraComponent = camera.AddComponent<CameraComponent>();
		ConfigureDefaultPerspectiveCamera(cameraComponent);
		cameraComponent.Primary = true;
		camera.GetComponent<TransformComponent>().Translation = { 0.0f, 2.2f, 7.5f };
		camera.GetComponent<TransformComponent>().Rotation = { glm::radians(-8.0f), 0.0f, 0.0f };

		auto light = scene->CreateEntity("Sun Light");
		auto& sunlight = light.AddComponent<DirectionalLightComponent>();
		sunlight.Direction = { -0.45f, -1.0f, -0.2f };
		sunlight.Color = { 1.0f, 0.96f, 0.9f, 1.0f };
		sunlight.Intensity = 1.4f;

		auto skybox = scene->CreateEntity("Skybox");
		auto& skyboxComponent = skybox.AddComponent<SkyboxComponent>();
		skyboxComponent.Exposure = 1.1f;
		skyboxComponent.DayNightBlend = 0.15f;

		auto sampleMesh = scene->CreateEntity("Sample Mesh");
		auto& sampleTransform = sampleMesh.GetComponent<TransformComponent>();
		sampleTransform.Translation = { 0.0f, 0.7f, 0.0f };
		sampleTransform.Scale = { 1.6f, 1.6f, 1.6f };
		auto& meshComponent = sampleMesh.AddComponent<MeshRendererComponent>();
		meshComponent.MeshAsset = "Models/PreviewCube.obj";
		meshComponent.MaterialAsset = "Materials/PreviewCube.mat";
		meshComponent.TintColor = { 0.82f, 0.88f, 0.96f, 1.0f };
		meshComponent.Reflectivity = 0.18f;
		meshComponent.ShineDamper = 24.0f;

		auto floor = scene->CreateEntity("Ground");
		auto& floorTransform = floor.GetComponent<TransformComponent>();
		floorTransform.Translation = { 0.0f, -0.6f, 0.0f };
		floorTransform.Scale = { 6.0f, 0.35f, 6.0f };
		auto& floorMesh = floor.AddComponent<MeshRendererComponent>();
		floorMesh.MeshAsset = "Models/PreviewCube.obj";
		floorMesh.MaterialAsset = "Materials/Ground.mat";
		floorMesh.TintColor = { 0.28f, 0.32f, 0.38f, 1.0f };

		auto renderBridge = scene->CreateEntity("Render Settings");
		auto& bridge = renderBridge.AddComponent<RenderFeatureBridgeComponent>();
		bridge.EnableShadows = true;
		bridge.EnableSkybox = true;

		return scene;
	}

	std::filesystem::path EditorLayer::EnsureProjectStartScene()
	{
		if (!Project::HasActive())
			return {};

		auto& config = Project::GetActive()->GetConfig();
		if (config.AssetDirectory.empty())
			return {};

		std::filesystem::path startScenePath = GetStartSceneAbsolutePath();
		if (startScenePath.empty())
		{
			config.StartScene = std::filesystem::path("Scenes") / "Main.hazel";
			startScenePath = GetStartSceneAbsolutePath();
		}

		if (startScenePath.empty())
			return {};

		std::error_code ec;
		std::filesystem::create_directories(startScenePath.parent_path(), ec);
		if (ec)
		{
			HZ_WARN("Could not create start scene directory {0}: {1}", startScenePath.parent_path().string(), ec.message());
			return {};
		}

		if (!std::filesystem::exists(startScenePath))
		{
			auto defaultScene = BuildDefaultSceneTemplate();
			SerializeScene(defaultScene, startScenePath);
			Project::SaveActive(GetProjectFilePath());
		}

		return startScenePath;
	}

	void EditorLayer::FocusSelectedEntity()
	{
		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		if (!selectedEntity || !selectedEntity.HasComponent<TransformComponent>())
			return;

		const auto& transform = selectedEntity.GetComponent<TransformComponent>();
		m_EditorCamera.Focus(transform.Translation, 8.0f);
		PushNotification("Focused entity: " + selectedEntity.GetName());
	}

	void EditorLayer::MarkSceneDirty()
	{
		if (m_SceneState == SceneState::Edit)
			m_SceneDirty = true;
	}

	void EditorLayer::MarkSceneClean()
	{
		m_SceneDirty = false;
	}

	std::string EditorLayer::GetSceneDisplayName() const
	{
		std::string sceneLabel = m_EditorScenePath.empty() ? std::string("Unsaved Scene") : m_EditorScenePath.filename().string();
		if (m_SceneDirty && m_SceneState == SceneState::Edit)
			sceneLabel += "*";
		return sceneLabel;
	}

	void EditorLayer::DrawNotificationToast()
	{
		if (m_NotificationTimer <= 0.0f || m_NotificationMessage.empty())
			return;

		const ImVec2 viewportPos = ImGui::GetMainViewport()->Pos;
		const ImVec2 viewportSize = ImGui::GetMainViewport()->Size;
		ImGui::SetNextWindowBgAlpha(0.82f);
		ImGui::SetNextWindowPos(ImVec2(viewportPos.x + viewportSize.x - 24.0f, viewportPos.y + 24.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));

		ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

		ImGui::Begin("EditorNotificationToast", nullptr, flags);
		ImGui::TextUnformatted(m_NotificationMessage.c_str());
		ImGui::End();
	}

	void EditorLayer::PushNotification(const std::string& message)
	{
		m_NotificationMessage = message;
		m_NotificationTimer = 2.8f;
	}

	bool EditorLayer::IsSelfTestRequested() const
	{
		return IsSelfTestRequested("--self-test-p0") || IsSelfTestRequested("--self-test-p1");
	}

	bool EditorLayer::IsSelfTestRequested(const char* flag) const
	{
		const auto& args = Application::Get().GetSpecification().CommandLineArgs;
		for (int index = 1; index < args.Count; index++)
		{
			const std::string_view argument = args[index];
			if (argument == flag)
				return true;
		}

		return false;
	}

	void EditorLayer::RunStartupSelfTestIfRequested()
	{
		if (!IsSelfTestRequested())
			return;

		bool passed = true;
		if (IsSelfTestRequested("--self-test-p0"))
		{
			const bool p0Passed = RunP0SelfTest();
			HZ_CORE_INFO("P0 self-test {0}", p0Passed ? "passed" : "failed");
			passed = passed && p0Passed;
		}

		if (IsSelfTestRequested("--self-test-p1"))
		{
			const bool p1Passed = RunP1SelfTest();
			HZ_CORE_INFO("P1 self-test {0}", p1Passed ? "passed" : "failed");
			passed = passed && p1Passed;
		}

		HZ_CORE_INFO("Startup self-test {0}", passed ? "passed" : "failed");
		Application::Get().Close();
	}

	bool EditorLayer::RunP0SelfTest()
	{
		const std::filesystem::path originalWorkingDirectory = std::filesystem::current_path();
		const std::filesystem::path reportPath = originalWorkingDirectory / "p0_selftest.log";
		std::ofstream report(reportPath, std::ios::trunc);
		auto logLine = [&report](const std::string& line)
		{
			report << line << '\n';
		};
		auto require = [&logLine](bool condition, const std::string& message)
		{
			if (!condition)
				logLine("FAIL: " + message);
			return condition;
		};
		const auto restoreWorkingDirectory = [&originalWorkingDirectory]()
		{
			std::error_code restoreEc;
			std::filesystem::current_path(originalWorkingDirectory, restoreEc);
		};

		bool passed = true;
		const std::filesystem::path tempRoot = originalWorkingDirectory / "SelfTest" / "P0";
		std::error_code ec;
		std::filesystem::remove_all(tempRoot, ec);
		std::filesystem::create_directories(tempRoot, ec);
		if (!require(!ec, "Could not create temporary self-test project directory"))
		{
			restoreWorkingDirectory();
			return false;
		}

		std::filesystem::current_path(tempRoot, ec);
		if (!require(!ec, "Could not switch to temporary self-test directory"))
		{
			restoreWorkingDirectory();
			return false;
		}

		Project::New();
		m_ProjectPath = tempRoot / "Hazelnut.hproj";
		Project::SaveActive(m_ProjectPath);
		m_ContentBrowserPanel.SetRootDirectory(Project::GetAssetDirectory());
		LoadProjectStartSceneOrDefault();

		const std::filesystem::path startScenePath = GetStartSceneAbsolutePath();
		passed &= require(!startScenePath.empty(), "Project start scene path should resolve");
		passed &= require(std::filesystem::exists(startScenePath), "Default start scene should be created on disk");
		passed &= require(m_EditorScenePath == startScenePath, "Editor should open the generated start scene file");
		passed &= require(!m_SceneDirty, "Freshly generated default scene should not be dirty");

		Entity editorEntity = m_EditorScene->FindEntityByName("Sample Mesh");
		passed &= require((bool)editorEntity, "Default scene should contain the Sample Mesh entity");
		if (editorEntity)
		{
			auto& editorTransform = editorEntity.GetComponent<TransformComponent>();
			const glm::vec3 originalTranslation = editorTransform.Translation;

			OnScenePlay();
			passed &= require(m_SceneState == SceneState::Play, "Play mode should become active");
			passed &= require(m_SceneHierarchyPanel.IsReadOnly(), "Hierarchy should be read-only during Play mode");

			Entity runtimeEntity = m_ActiveScene->GetEntityByUUID(editorEntity.GetUUID());
			passed &= require((bool)runtimeEntity, "Runtime scene should contain copied Sample Mesh entity");
			if (runtimeEntity)
				runtimeEntity.GetComponent<TransformComponent>().Translation += glm::vec3(4.0f, 0.0f, 0.0f);

			OnSceneStop();
			passed &= require(m_SceneState == SceneState::Edit, "Stop should return the editor to Edit mode");
			passed &= require(!m_SceneHierarchyPanel.IsReadOnly(), "Hierarchy should become editable after Stop");
			passed &= require(m_EditorScene->GetEntityByUUID(editorEntity.GetUUID()).GetComponent<TransformComponent>().Translation == originalTranslation,
				"Play mode changes must not leak back into the editor scene");

			OnSceneSimulate();
			passed &= require(m_SceneState == SceneState::Simulate, "Simulate mode should become active");
			Entity simulatedEntity = m_ActiveScene->GetEntityByUUID(editorEntity.GetUUID());
			passed &= require((bool)simulatedEntity, "Simulate mode should also use a copied runtime scene");
			if (simulatedEntity)
				simulatedEntity.GetComponent<TransformComponent>().Translation += glm::vec3(0.0f, 3.0f, 0.0f);

			OnSceneStop();
			passed &= require(m_EditorScene->GetEntityByUUID(editorEntity.GetUUID()).GetComponent<TransformComponent>().Translation == originalTranslation,
				"Simulate mode changes must not leak back into the editor scene");
		}

		SceneSerializer serializer(m_EditorScene);
		const std::string serializedScene = serializer.SerializeToString();
		passed &= require(!serializedScene.empty(), "Scene serialization should produce non-empty data");

		if (passed)
			logLine("PASS: P0 self-test completed successfully");
		else
			logLine("FAIL: P0 self-test completed with errors");

		restoreWorkingDirectory();
		return passed;
	}

	bool EditorLayer::RunP1SelfTest()
	{
		const std::filesystem::path originalWorkingDirectory = std::filesystem::current_path();
		const std::filesystem::path reportPath = originalWorkingDirectory / "p1_selftest.log";
		std::ofstream report(reportPath, std::ios::trunc);
		auto logLine = [&report](const std::string& line)
		{
			report << line << '\n';
		};
		auto require = [&logLine](bool condition, const std::string& message)
		{
			if (!condition)
				logLine("FAIL: " + message);
			return condition;
		};
		const auto restoreWorkingDirectory = [&originalWorkingDirectory]()
		{
			std::error_code restoreEc;
			std::filesystem::current_path(originalWorkingDirectory, restoreEc);
		};

		bool passed = true;
		const std::filesystem::path tempRoot = originalWorkingDirectory / "SelfTest" / "P1";
		std::error_code ec;
		std::filesystem::remove_all(tempRoot, ec);
		std::filesystem::create_directories(tempRoot, ec);
		if (!require(!ec, "Could not create temporary P1 self-test project directory"))
		{
			restoreWorkingDirectory();
			return false;
		}

		std::filesystem::current_path(tempRoot, ec);
		if (!require(!ec, "Could not switch to temporary P1 self-test directory"))
		{
			restoreWorkingDirectory();
			return false;
		}

		Project::New();
		m_ProjectPath = tempRoot / "Hazelnut.hproj";
		Project::SaveActive(m_ProjectPath);
		m_ContentBrowserPanel.SetRootDirectory(Project::GetAssetDirectory());

		auto scene = BuildDefaultSceneTemplate();
		Entity pointLight = scene->CreateEntity("Fill Light");
		pointLight.GetComponent<TransformComponent>().Translation = { 2.0f, 1.6f, 1.4f };
		auto& pointLightComponent = pointLight.AddComponent<PointLightComponent>();
		pointLightComponent.Color = { 1.0f, 0.78f, 0.52f, 1.0f };
		pointLightComponent.Intensity = 2.2f;
		pointLightComponent.Range = 9.0f;

		Entity terrain = scene->CreateEntity("Terrain");
		terrain.GetComponent<TransformComponent>().Translation = { 0.0f, -1.1f, 0.0f };
		auto& terrainComponent = terrain.AddComponent<TerrainComponent>();
		terrainComponent.WorldSize = { 56.0f, 56.0f };
		terrainComponent.TintColor = { 0.42f, 0.54f, 0.36f, 1.0f };

		Entity water = scene->CreateEntity("Water");
		water.GetComponent<TransformComponent>().Translation = { 0.0f, -0.28f, 0.0f };
		auto& waterComponent = water.AddComponent<WaterComponent>();
		waterComponent.Size = { 20.0f, 20.0f };
		waterComponent.Height = 0.0f;

		Entity particles = scene->CreateEntity("Particles");
		particles.GetComponent<TransformComponent>().Translation = { 1.2f, 0.0f, 0.8f };
		auto& particleEmitter = particles.AddComponent<ParticleEmitterComponent>();
		particleEmitter.SpawnRate = 28.0f;
		particleEmitter.StartColor = { 1.0f, 0.72f, 0.24f, 1.0f };
		particleEmitter.EndColor = { 0.85f, 0.16f, 0.04f, 0.0f };

		Entity fog = scene->CreateEntity("Fog");
		auto& fogComponent = fog.AddComponent<FogComponent>();
		fogComponent.Color = { 0.60f, 0.70f, 0.78f, 1.0f };
		fogComponent.Density = 0.02f;

		Entity postProcess = scene->CreateEntity("Post Process");
		auto& postProcessComponent = postProcess.AddComponent<PostProcessVolumeComponent>();
		postProcessComponent.EnableBloom = true;
		postProcessComponent.BloomIntensity = 0.72f;

		Entity environmentProbe = scene->CreateEntity("Environment Probe");
		environmentProbe.GetComponent<TransformComponent>().Translation = { 0.0f, 2.0f, 0.0f };
		auto& probeComponent = environmentProbe.AddComponent<EnvironmentProbeComponent>();
		probeComponent.CubemapAsset = "Skybox/Default";

		Entity renderBridge = scene->FindEntityByName("Render Settings");
		passed &= require((bool)renderBridge, "Default scene should include Render Settings");
		if (renderBridge)
		{
			auto& bridge = renderBridge.GetComponent<RenderFeatureBridgeComponent>();
			bridge.EnableBloom = true;
			bridge.EnableWater = true;
			bridge.EnableFog = true;
			bridge.EnableTerrain = true;
			bridge.EnableParticles = true;
			bridge.EnableEnvironment = true;
		}

		const std::filesystem::path scenePath = Project::GetAssetFileSystemPath(std::filesystem::path("Scenes") / "P1Validation.hazel");
		std::filesystem::create_directories(scenePath.parent_path(), ec);
		SerializeScene(scene, scenePath);

		auto reloadedScene = std::make_shared<Scene>();
		SceneSerializer serializer(reloadedScene);
		const bool deserialized = serializer.Deserialize(scenePath.string());
		passed &= require(deserialized, "Reloading the P1 validation scene should succeed");
		if (deserialized)
		{
			const auto frameData = Scene3DRenderDriver::CollectFrameData(reloadedScene);
			passed &= require(frameData.Meshes.size() >= 2, "Reloaded scene should keep mesh renderers");
			passed &= require(frameData.DirectionalLights.size() == 1, "Reloaded scene should keep one directional light");
			passed &= require(frameData.PointLights.size() == 1, "Reloaded scene should keep one point light");
			passed &= require(frameData.Skybox.has_value(), "Reloaded scene should keep the skybox");
			passed &= require(frameData.Fog.has_value(), "Reloaded scene should keep the fog volume");
			passed &= require(frameData.PostProcess.has_value(), "Reloaded scene should keep the post process volume");
			passed &= require(frameData.Water.size() == 1, "Reloaded scene should keep the water component");
			passed &= require(frameData.Terrain.size() == 1, "Reloaded scene should keep the terrain component");
			passed &= require(frameData.ParticleEmitters.size() == 1, "Reloaded scene should keep the particle emitter");
			passed &= require(frameData.EnvironmentProbes.size() == 1, "Reloaded scene should keep the environment probe");

			const auto summary = SceneRenderExtensions::BuildFeatureSummary(reloadedScene);
			passed &= require(summary.HasShadows && summary.HasBloom && summary.HasSkybox && summary.HasWater
				&& summary.HasFog && summary.HasTerrain && summary.HasParticles && summary.HasEnvironment,
				"Feature summary should report every P1 render feature");

			const auto postProcessResult = PostProcessRenderer::BuildResult(frameData);
			passed &= require(postProcessResult.BloomIntensity > 0.0f, "Post-process result should preserve bloom intensity");
			passed &= require(postProcessResult.BlurStrength > 0.0f && postProcessResult.CombineStrength > 0.0f,
				"Post-process result should build blur/combine strengths");
			passed &= require(postProcessResult.BrightColor.a > 0.0f && postProcessResult.OverlayColor.a > 0.0f,
				"Post-process result should build bright and composite overlays");

			EditorCamera cameraA(35.0f, 16.0f / 9.0f, 0.1f, 250.0f);
			cameraA.SetViewportSize(1280.0f, 720.0f);
			cameraA.Focus(glm::vec3(0.0f, 0.4f, 0.0f), 9.0f);
			const auto shadowA = ShadowRenderer::Render(frameData, cameraA.GetProjection(), cameraA.GetViewMatrix());
			passed &= require(shadowA.Enabled, "Shadow renderer should enable shadows for the validation scene");
			passed &= require(shadowA.DepthTextureRendererID != 0, "Shadow renderer should produce a depth texture");
			passed &= require(shadowA.DepthMapResolution >= 1024, "Shadow renderer should allocate a usable shadow-map resolution");
			passed &= require(shadowA.RenderedCasterCount >= 3, "Shadow renderer should submit mesh and terrain casters into the depth pass");

			EditorCamera cameraB(35.0f, 16.0f / 9.0f, 0.1f, 250.0f);
			cameraB.SetViewportSize(1280.0f, 720.0f);
			cameraB.Focus(glm::vec3(2.0f, 0.4f, 2.0f), 9.0f);
			const auto shadowB = ShadowRenderer::Render(frameData, cameraB.GetProjection(), cameraB.GetViewMatrix());
			passed &= require(shadowB.Enabled, "Shadow renderer should stay enabled after camera rotation");
			passed &= require(shadowB.DepthTextureRendererID == shadowA.DepthTextureRendererID,
				"Shadow renderer should reuse the same shadow-map allocation across camera updates");

			const glm::vec3 extentA = shadowA.LightMaxExtents - shadowA.LightMinExtents;
			const glm::vec3 extentB = shadowB.LightMaxExtents - shadowB.LightMinExtents;
			passed &= require(glm::all(glm::greaterThan(extentA, glm::vec3(0.01f))), "Shadow extents for camera A should stay positive");
			passed &= require(glm::all(glm::greaterThan(extentB, glm::vec3(0.01f))), "Shadow extents for camera B should stay positive");
			passed &= require(glm::length(shadowA.FocusCenter - shadowB.FocusCenter) < 12.0f,
				"Shadow focus center should move smoothly when the camera rotates");
			passed &= require(glm::abs(extentA.x - extentB.x) < 20.0f && glm::abs(extentA.y - extentB.y) < 20.0f,
				"Shadow projection size should not collapse when the camera rotates");

			Scene3DFrameData terrainOnlyFrameData = frameData;
			for (auto& mesh : terrainOnlyFrameData.Meshes)
				mesh.CastShadows = false;
			const auto terrainOnlyShadow = ShadowRenderer::Render(terrainOnlyFrameData, cameraA.GetProjection(), cameraA.GetViewMatrix());
			passed &= require(terrainOnlyShadow.Enabled, "Shadow renderer should stay enabled with terrain-only shadow casters");
			passed &= require(terrainOnlyShadow.RenderedCasterCount == terrainOnlyFrameData.Terrain.size(),
				"Terrain-only shadow pass should submit each terrain caster exactly once");
			TerrainRenderer::Render(cameraA, frameData, shadowA);
			const auto terrainStats = TerrainRenderer::GetDebugStats();
			passed &= require(terrainStats.SubmittedTerrainCount == frameData.Terrain.size(),
				"Terrain renderer should submit every terrain surface");
			passed &= require(terrainStats.ShadowedTerrainCount == frameData.Terrain.size(),
				"Terrain renderer should bind shadow reception for every shadow-enabled terrain");
			float terrainHeight = 0.0f;
			glm::vec3 terrainNormal(0.0f, 1.0f, 0.0f);
			passed &= require(reloadedScene->SampleTerrainSurface(0.0f, 0.0f, terrainHeight, terrainNormal),
				"Terrain surface sampling should resolve a world-space height and normal");
			passed &= require(glm::length(terrainNormal) > 0.5f,
				"Terrain surface sampling should return a normalized-ish terrain normal");
			ParticleRenderer::Render(cameraA.GetProjection(), cameraA.GetViewMatrix(), frameData, 1.0f);
			const auto particleStats = ParticleRenderer::GetDebugStats();
			passed &= require(particleStats.SubmittedEmitterCount == frameData.ParticleEmitters.size(),
				"Particle renderer should submit every particle emitter");
			passed &= require(particleStats.ActiveParticleCount > 0 && particleStats.DrawnParticleCount > 0,
				"Particle renderer should simulate and draw active particles");
		}

		if (passed)
			logLine("PASS: P1 self-test completed successfully");
		else
			logLine("FAIL: P1 self-test completed with errors");

		restoreWorkingDirectory();
		return passed;
	}

	void EditorLayer::BeginSceneEditSession()
	{
		if (m_EditSessionActive || m_SceneState != SceneState::Edit)
			return;

		CaptureUndoSnapshot();
		m_EditSessionActive = true;
	}

	void EditorLayer::CommitSceneEditSession()
	{
		m_EditSessionActive = false;
	}

	void EditorLayer::CaptureUndoSnapshot()
	{
		if (m_SuspendUndoCapture || !m_EditorScene || m_SceneState != SceneState::Edit)
			return;

		SceneSerializer serializer(m_EditorScene);
		m_UndoStack.push_back(serializer.SerializeToString());
		m_RedoStack.clear();
	}

	bool EditorLayer::UndoLastAction()
	{
		if (m_UndoStack.empty() || !m_EditorScene || m_SceneState != SceneState::Edit)
			return false;

		SceneSerializer serializer(m_EditorScene);
		m_RedoStack.push_back(serializer.SerializeToString());
		const std::string snapshot = m_UndoStack.back();
		m_UndoStack.pop_back();

		if (!RestoreSceneSnapshot(snapshot))
			return false;

		PushNotification("Undo");
		return true;
	}

	bool EditorLayer::RedoLastAction()
	{
		if (m_RedoStack.empty() || !m_EditorScene || m_SceneState != SceneState::Edit)
			return false;

		SceneSerializer serializer(m_EditorScene);
		m_UndoStack.push_back(serializer.SerializeToString());
		const std::string snapshot = m_RedoStack.back();
		m_RedoStack.pop_back();

		if (!RestoreSceneSnapshot(snapshot))
			return false;

		PushNotification("Redo");
		return true;
	}

	bool EditorLayer::RestoreSceneSnapshot(const std::string& snapshot)
	{
		if (!m_EditorScene)
			return false;

		m_SuspendUndoCapture = true;
		SceneSerializer serializer(m_EditorScene);
		const bool restored = serializer.DeserializeFromString(snapshot);
		m_SuspendUndoCapture = false;
		if (!restored)
			return false;

		SetEditorScene(m_EditorScene, m_EditorScenePath);
		MarkSceneDirty();
		return true;
	}


}


