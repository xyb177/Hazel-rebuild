#include "EditorLayer.h"
#include <imgui/imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Platform/OpenGL/OpenGLShader.h"
#include "Hazel/Renderer/Shader.h"
#include <chrono>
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
			if (m_EditorScene && m_ViewportSize.x > 0.0f && m_ViewportSize.y > 0.0f)
				m_EditorScene->OnViewportResize((uint32_t)m_ViewportSize.x, (uint32_t)m_ViewportSize.y);

			if (m_EditorScene)
				m_EditorScene->OnUpdateEditor(ts, m_EditorCamera);

			auto[mx, my] = ImGui::GetMousePos();
			mx -= m_ViewportBounds[0].x;
			my -= m_ViewportBounds[0].y;
			glm::vec2 viewportSize = m_ViewportBounds[1] - m_ViewportBounds[0];
			my = viewportSize.y - my;
			int mouseX = (int)mx;
			int mouseY = (int)my;

			if (mouseX >= 0 && mouseY >= 0 && mouseX < (int)viewportSize.x && mouseY < (int)viewportSize.y)
			{
				int pixelData = m_Framebuffer->ReadPixel(1, mouseX, mouseY);
				m_HoveredEntity = pixelData == -1 ? Entity() : Entity((entt::entity)pixelData, m_EditorScene.get());
			}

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
				m_ActiveScene->OnRenderRuntimePreview();
			else
				m_ActiveScene->OnUpdateRuntime(ts);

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
				DrawCreateEntityMenuItems();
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
			ImGui::TextColored(playing ? ImVec4(0.95f, 0.45f, 0.25f, 1.0f) : ImVec4(0.70f, 0.78f, 0.92f, 1.0f),
				playing ? "Runtime Preview Active: editing is paused while the scene is running." : "Edit Mode: use W/E/R for gizmos. Ctrl + D duplicates the selected entity.");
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
		ImGui::TextDisabled("Runtime Preview");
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
				if (m_HoveredEntity)
					m_SceneHierarchyPanel.SetSelectedEntity(m_HoveredEntity);
			}
		}
		return false;
	}

	void EditorLayer::NewProject()
	{
		Project::New();
		m_ProjectPath.clear();
		m_ContentBrowserPanel.SetRootDirectory(Project::GetAssetDirectory());
		RefreshScriptEngine();
		NewScene();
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

	void EditorLayer::OnSceneStop()
	{
		if (m_SceneState == SceneState::Edit)
			return;

		if (m_ActiveScene)
			m_ActiveScene->OnRuntimeStop();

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
		mesh.MeshAsset = "Models/Prototype.obj";
		mesh.MaterialAsset = "Materials/Default3D.mat";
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
		if (ImGui::MenuItem("Circle"))
			CreateCircleEntity();
		if (ImGui::MenuItem("Physics Body"))
			CreatePhysicsEntity();
	}

	void EditorLayer::DrawToolbar()
	{
		ImGui::Begin("Toolbar", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

		const bool playing = m_SceneState == SceneState::Play;
		ImGui::TextUnformatted("Create");
		ImGui::SameLine();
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

		ImGui::Separator();
		ImGui::TextUnformatted("Mode");
		ImGui::SameLine();
		ImGui::TextColored(playing ? ImVec4(0.95f, 0.45f, 0.25f, 1.0f) : ImVec4(0.35f, 0.85f, 0.45f, 1.0f), playing ? "Play" : "Edit");
		ImGui::SameLine();
		if (!playing)
		{
			if (ImGui::Button("Play", ImVec2(100.0f, 0.0f)))
				OnScenePlay();
		}
		else if (ImGui::Button("Stop", ImVec2(100.0f, 0.0f)))
		{
			OnSceneStop();
		}

		ImGui::SameLine();
		if (ImGui::Button("Duplicate", ImVec2(100.0f, 0.0f)))
			OnDuplicateEntity();

		ImGui::End();
	}

	void EditorLayer::DrawStatusBar()
	{
		ImGui::Begin("Status", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

		const bool playing = m_SceneState == SceneState::Play;
		const auto stats = Hazel::Renderer2D::GetStats();
		const auto sceneLabel = GetSceneDisplayName();
		const auto projectLabel = Project::HasActive() ? Project::GetActive()->GetConfig().Name : "No Project";
		const auto featureSummary = SceneRenderExtensions::BuildFeatureSummary(m_EditorScene);
		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();

		ImGui::Text("Project: %s", projectLabel.c_str());
		ImGui::SameLine();
		ImGui::Text("| Scene: %s", sceneLabel.c_str());
		ImGui::SameLine();
		ImGui::Text("| State: %s", playing ? "Play" : "Edit");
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

		NewScene();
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
		const bool changed = mesh.MeshAsset != meshAsset
			|| mesh.MaterialAsset != materialAsset
			|| mesh.TintColor != action.ColorValue
			|| mesh.CastShadows != action.BoolValues[0]
			|| mesh.ReceiveShadows != action.BoolValues[1];
		if (!changed)
			return false;

		CaptureUndoSnapshot();
		mesh.MeshAsset = meshAsset;
		mesh.MaterialAsset = materialAsset;
		mesh.TintColor = action.ColorValue;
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
		const bool changed = skybox.CubemapAsset != cubemapAsset || skybox.Exposure != action.FloatValue;
		if (!changed)
			return false;

		CaptureUndoSnapshot();
		skybox.CubemapAsset = cubemapAsset;
		skybox.Exposure = action.FloatValue;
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
			|| bridge.ExternalProfile != profile;
		if (!changed)
			return false;

		CaptureUndoSnapshot();
		bridge.EnableShadows = action.BoolValues[0];
		bridge.EnableBloom = action.BoolValues[1];
		bridge.EnableSkybox = action.BoolValues[2];
		bridge.EnableWater = action.BoolValues[3];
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
		cameraComponent.Primary = true;
		cameraComponent.PerspectiveProjection = true;
		cameraComponent.Camera.SetProjectionType(SceneCamera::ProjectionType::Perspective);
		camera.GetComponent<TransformComponent>().Translation = { 0.0f, 2.5f, 8.0f };

		auto light = scene->CreateEntity("Sun Light");
		light.AddComponent<DirectionalLightComponent>();

		auto previewSprite = scene->CreateEntity("Preview Sprite");
		auto& previewTransform = previewSprite.GetComponent<TransformComponent>();
		previewTransform.Translation = { 0.0f, 0.75f, 0.0f };
		previewTransform.Scale = { 2.5f, 2.5f, 1.0f };
		previewSprite.AddComponent<SpriteRendererComponent>(glm::vec4{ 0.22f, 0.68f, 0.36f, 1.0f });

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


