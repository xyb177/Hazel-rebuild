# Hazel Rebuild

Hazel Rebuild is a Windows-first editor-focused rebuild based on TheCherno's Hazel, with the current work centered on two goals:

- rebuilding a cleaner `Hazelnut` editor workflow around project/scene assets
- migrating toward a component-driven 3D scene pipeline without bringing tutorial-style application flow into the engine

This repository keeps Hazel as the structural baseline, then layers in:

- project-driven scene loading through `.hproj`
- `Scene View` / `Game View` / `Play-Stop` editor workflow
- asset-root-constrained scene and content browser flows
- runtime scene isolation through `Scene::Copy`
- early 3D rendering components and scene-collected render data
- C# scripting through Mono with editor field editing and assembly reload

## Current Status

The phase-1 editor and asset-flow rebuild is in place:

- `OpenProject / SaveProject`
- `OpenScene / SaveScene / SaveSceneAs`
- project `StartScene` loading
- content browser asset operations constrained to the active asset directory
- runtime/editor scene separation on `Play / Stop`

The repo also contains the in-progress phase-2 3D chain:

- `MeshRendererComponent`
- `DirectionalLightComponent`
- `PointLightComponent`
- `SkyboxComponent`
- scene-driven 3D frame collection and rendering scaffolding

## Repository Layout

- `Hazel/`
  Engine runtime, renderer, scene system, project system, scripting bridge
- `Hazelnut/`
  Editor application, panels, default project, scenes, script assets
- `Hazel-ScriptCore/`
  Managed C# API surface exposed to gameplay/editor scripts
- `Sandbox/`
  Original Hazel sample runtime app

## Main Editor Flow

Open the rebuilt editor:

```powershell
E:\engine\Hazel_rebuild\bin\Debug-windows-x86_64\Hazelnut\Hazelnut.exe
```

Key behaviors in the current build:

- the editor resolves its working directory automatically so shader paths work when launched from the build output folder
- startup scene comes from `Hazelnut/Hazelnut.hproj`
- scene files are expected to live under the active project asset directory
- `Game View` previews the primary camera output
- `Play` creates a runtime copy of the editor scene instead of mutating the edit scene directly

## Building

Recommended environment:

- Windows
- Visual Studio 2022
- MSBuild 17+

Build the editor in Debug:

```powershell
& 'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' Hazelnut\Hazelnut.vcxproj /t:Build /p:Configuration=Debug /p:Platform=x64 /m
```

Build managed script core:

```powershell
& 'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' Hazel-ScriptCore\Hazel-ScriptCore.csproj /p:Configuration=Debug /p:Platform=x64
```

Build sample gameplay scripts:

```powershell
& 'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' Hazelnut\SandboxProject\Assets\Scripts\Sandbox.csproj /p:Configuration=Debug /p:Platform=x64
```

## Scripting

Current scripting functionality exposed in this rebuild:

- C# script classes bound through `ScriptComponent`
- `OnCreate()` / `OnUpdate(float ts)` lifecycle
- public field reflection and scene serialization
- editor-side field editing in the inspector
- `Ctrl + R` assembly reload in the editor
- entity lookup and basic component queries from managed code

The sample script project lives in:

- `Hazelnut/SandboxProject/Assets/Scripts`

Runtime script binaries are loaded from:

- `Hazelnut/assets/Scripts/Binaries`

## Notes

- This is not a clean mirror of upstream Hazel anymore; it is a rebuilt derivative work for editor and engine experimentation.
- Debug builds currently avoid depending on the Vulkan shader compile chain and use the OpenGL shader path for the rebuilt editor flow.
- Some generated/local files such as editor layout, script intermediates, and compiled binaries should remain untracked unless intentionally versioned.
