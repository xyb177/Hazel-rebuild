#pragma once

#include "Hazel.h"
#include "Panels/ContentBrowserPanel.h"
#include "Panels/SceneHierarchyPanel.h"
#include <filesystem>
#include "Hazel/Renderer/EditorCamera.h"
#include <imgui/imgui.h>

namespace Hazel
{
    class EditorLayer : public Layer
    {
    public:
        EditorLayer();
        virtual ~EditorLayer() = default;
        virtual void OnAttach() override;
        virtual void OnDetach() override;

        void OnUpdate(Timestep ts) override;
        virtual void OnImGuiRender() override;
        void OnEvent(Event& e) override;
    private:
        bool OnKeyPressed(KeyPressedEvent& e);
        bool OnMouseButtonPressed(MouseButtonPressedEvent& e);

        void NewProject();
		bool OpenProject();
		void OpenProject(const std::filesystem::path& path);
		void SaveProject();

        void NewScene();
        void OpenScene();
        void OpenScene(const std::filesystem::path& path);
        void SaveScene();
        void SaveSceneAs();
        void OnScenePlay();
        void OnSceneSimulate();
        void OnSceneStop();
        Entity CreateEntity(const std::string& name);
        Entity CreateCameraEntity();
        Entity CreateSpriteEntity();
        Entity CreateSpriteEntity(const std::string& name, const std::filesystem::path& texturePath);
        Entity CreateCircleEntity();
        Entity CreatePhysicsEntity();
        Entity CreateMeshEntity();
        Entity CreateDirectionalLightEntity();
        Entity CreatePointLightEntity();
        Entity CreateSkyboxEntity();
        Entity CreateWaterEntity();
        Entity CreateTerrainEntity();
        Entity CreateParticleEmitterEntity();
        Entity CreateFogEntity();
        Entity CreatePostProcessVolumeEntity();
        Entity CreateEnvironmentProbeEntity();
        void ConfigureDefaultPerspectiveCamera(CameraComponent& cameraComponent) const;
        void PlaceEntityInFrontOfCamera(Entity entity, float distance = 6.0f, float horizontalOffset = 0.0f);
        bool TryPlaceEntityInFrontOfPrimaryCamera(Entity entity, float distance = 6.0f, float horizontalOffset = 0.0f);
        void DrawCreateEntityMenuItems();
        void DrawToolbar();
        void DrawStatusBar();
        void SetupDefaultDockspace(ImGuiID dockspaceID) const;
        void DrawSelectionOverlay();
        void DrawViewportDropTarget();
        void DrawNotificationToast();
        bool GetSceneViewportMousePosition(glm::vec2& outViewportPosition) const;
        bool TryGetSceneViewportRay(glm::vec3& outOrigin, glm::vec3& outDirection) const;
        void UpdateSceneHoverState(const std::shared_ptr<Scene>& sceneViewportScene);
        bool PlaceSelectedEntityOnHoveredTerrain(bool alignToNormal);
        void FocusSelectedEntity();
        void MarkSceneDirty();
        void MarkSceneClean();
        std::string GetSceneDisplayName() const;
        std::filesystem::path GetAssetPath(const std::filesystem::path& relativePath) const;
        std::shared_ptr<Scene> BuildDefaultSceneTemplate() const;
        std::filesystem::path EnsureProjectStartScene();
        void LoadProjectStartSceneOrDefault();
        void SetEditorScene(const std::shared_ptr<Scene>& scene, const std::filesystem::path& scenePath = {});
        void HandleContentBrowserAction(const ContentBrowserPanel::Action& action);
        void HandleSceneHierarchyAction(const SceneHierarchyPanel::Action& action);
        void BeginSceneEditSession();
        void CommitSceneEditSession();
        void CaptureUndoSnapshot();
        bool UndoLastAction();
        bool RedoLastAction();
        bool RestoreSceneSnapshot(const std::string& snapshot);
        bool RenameEntity(Entity entity, const std::string& newName);
        bool ResetEntityTransform(Entity entity);
        bool AssignSpriteTexture(Entity entity, const std::filesystem::path& relativeTexturePath);
        bool ClearSpriteTexture(Entity entity);
        bool UpdateMeshRenderer(Entity entity, const SceneHierarchyPanel::Action& action);
        bool UpdateSkybox(Entity entity, const SceneHierarchyPanel::Action& action);
        bool UpdateRenderFeatureBridge(Entity entity, const SceneHierarchyPanel::Action& action);
        void RefreshScriptEngine();
        bool ReloadScriptAssembly();
        std::filesystem::path CreateSceneInDirectory(const std::filesystem::path& relativeDirectory);
        std::filesystem::path CreateFolderInDirectory(const std::filesystem::path& relativeDirectory);
        std::filesystem::path DuplicateAssetPath(const std::filesystem::path& relativePath);
        bool RenameAssetPath(const std::filesystem::path& oldRelativePath, const std::filesystem::path& requestedRelativePath);
        void RepathSceneAssetReferences(const std::filesystem::path& oldRelativePath, const std::filesystem::path& newRelativePath);
        void ClearSceneAssetReferences(const std::filesystem::path& relativePath);
        void RepathProjectAssetReferences(const std::filesystem::path& oldRelativePath, const std::filesystem::path& newRelativePath);
        void ClearProjectAssetReferences(const std::filesystem::path& relativePath);
        static std::filesystem::path RewriteRelativePathPrefix(const std::filesystem::path& value, const std::filesystem::path& oldPrefix, const std::filesystem::path& newPrefix);
        static std::string NormalizeAssetReference(const std::filesystem::path& assetPath);
        static bool AssetReferenceMatches(const std::string& reference, const std::filesystem::path& relativePath);
        bool AddDefaultComponentToEntity(Entity entity, SceneHierarchyPanel::ActionType actionType);
        bool RemoveComponentFromEntity(Entity entity, SceneHierarchyPanel::ActionType actionType);
        void PushNotification(const std::string& message);
        bool IsSelfTestRequested() const;
        bool IsSelfTestRequested(const char* flag) const;
        void RunStartupSelfTestIfRequested();
        bool RunP0SelfTest();
        bool RunP1SelfTest();
        std::filesystem::path GetProjectFilePath() const;
        std::filesystem::path GetProjectScenePath(const std::filesystem::path& scenePath) const;
        std::filesystem::path GetStartSceneAbsolutePath() const;
        bool IsPathInsideDirectory(const std::filesystem::path& path, const std::filesystem::path& directory) const;
        std::filesystem::path GetAssetRelativePath(const std::filesystem::path& path) const;
        std::filesystem::path NormalizeAssetRelativePath(const std::filesystem::path& path, bool allowEmpty = false) const;
        std::filesystem::path SanitizeSceneAssetPath(const std::filesystem::path& path);
        void SyncProjectStartScene(const std::filesystem::path& scenePath);

        void SerializeScene(std::shared_ptr<Scene> scene, const std::filesystem::path& path);

        void OnDuplicateEntity();

    private:
        std::shared_ptr<Shader> m_Shader;

        std::shared_ptr<VertexBuffer> m_VertexBuffer;
    	std::shared_ptr<IndexBuffer> m_IndexBuffer;
        std::shared_ptr<VertexArray> m_VertexArray;
        OrthographicCameraController m_CameraController;
        std::shared_ptr<Texture2D> m_Texture;

        std::shared_ptr<Framebuffer> m_Framebuffer;
        std::shared_ptr<Framebuffer> m_GameFramebuffer;

        std::shared_ptr<Scene> m_ActiveScene;
		std::shared_ptr<Scene> m_EditorScene;
        std::filesystem::path m_EditorScenePath;
        std::filesystem::path m_ProjectPath;
        Entity m_SquareEntity;
        Entity m_CameraEntity; 
        Entity m_SecondCamera;
        Entity m_HoveredEntity;
        
        bool m_PrimaryCamera = true;

        EditorCamera m_EditorCamera;
        
        bool m_ViewportFocused = false;
        bool m_ViewportHovered = false;
        bool m_GameViewportFocused = false;
        bool m_GameViewportHovered = false;
        
        glm::vec2 m_ViewportSize = { 0.0f, 0.0f };
        glm::vec2 m_GameViewportSize = { 0.0f, 0.0f };
        glm::vec2 m_ViewportBounds[2];
        glm::vec3 m_HoveredTerrainPoint = { 0.0f, 0.0f, 0.0f };
        glm::vec3 m_HoveredTerrainNormal = { 0.0f, 1.0f, 0.0f };
        bool m_HasHoveredTerrainPoint = false;

        glm::vec4 m_SquareColor = {0.2f,0.2f, 0.8f,1.0f};

        int m_GizmoType = -1;
        bool m_ResetDockspaceLayout = true;
        std::string m_NotificationMessage;
        float m_NotificationTimer = 0.0f;
        bool m_SceneDirty = false;
        std::vector<std::string> m_UndoStack;
        std::vector<std::string> m_RedoStack;
        bool m_SuspendUndoCapture = false;
        bool m_EditSessionActive = false;
        bool m_GizmoEditActive = false;

        enum class SceneState
		{
			Edit = 0, Play = 1, Simulate = 2
		};
        SceneState m_SceneState = SceneState::Edit;

        SceneHierarchyPanel m_SceneHierarchyPanel;
        ContentBrowserPanel m_ContentBrowserPanel;
    };
}
