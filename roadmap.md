# Katz Engine — Development Roadmap

This roadmap describes the intended development direction of Katz Engine. Items are goals unless explicitly marked complete. Priorities and implementation details may change as prototypes, performance measurements, and platform constraints provide evidence.

## Development principles

1. Performance, profiling, and memory use are core requirements.
2. Keep the engine modular and maintainable.
3. Prefer clear interfaces and replaceable subsystems.
4. Test on multiple platforms wherever practical.
5. Review every third-party dependency for maintenance, platform fit, and licensing.
6. Make advanced rendering features optional where appropriate.
7. Protect users and projects from unsafe mods and plugins.
8. Build and validate the foundation before expanding features.

---

## Phase 0 — Project infrastructure

- [x] Establish repository structure.
- [ ] Add the intended Apache License 2.0 license text.
- [ ] Establish C++ formatting and naming conventions.
- [x] Configure the CMake project.
- [x] Set C++20 as the baseline.
- [ ] Define optional C++23 feature detection.
- [ ] Establish dependency and license tracking.
- [ ] Add automated build infrastructure.
- [x] Establish testing conventions.
- [ ] Document the development environment.

**Exit goal:** A clean repository with a documented, repeatable build process.

## Phase 1 — Core engine

- [x] Core types and utilities.
- [x] Logging and diagnostics.
- [ ] Error handling and assertions.
- [ ] Memory-management strategy.
- [ ] Resource handles and lifetime rules.
- [x] File-system abstraction.
- [ ] Configuration system.
- [ ] Event system.
- [x] Threading utilities.
- [x] Job system and task scheduling.
- [ ] Profiling foundation.
- [x] Unit-test foundation.

**Exit goal:** A minimal engine application initializes, runs, and shuts down reliably.

## Phase 2 — Platform foundation

- [x] Window creation and management.
- [x] Keyboard and mouse input.
- [ ] Gamepad input.
- [x] Timing and frame management.
- [ ] Platform service abstractions.
- [x] Initial Linux implementation.
- [ ] Windows implementation.
- [ ] macOS implementation.

**Exit goal:** A test application opens a window and processes input.

## Phase 3 — Rendering foundation

- [x] Design the rendering hardware interface (RHI).
- [x] GPU resource management.
- [x] Buffers and textures.
- [x] Shader and pipeline management.
- [x] Render targets.
- [x] GPU synchronization and resource lifetime rules.
- [ ] Evaluate rendering backends.
- [ ] Add rendering diagnostics.

Vulkan is the current first renderer. Keep the rendering abstraction backend-neutral and evaluate additional backends only when platform requirements, performance measurements, maintenance, or licensing justify doing so.

**Exit goal:** Render a basic scene through the engine abstraction.

## Phase 4 — Graphics and renderer

- [x] Cameras and transforms.
- [x] Mesh rendering.
- [x] Materials and material instances.
- [x] Basic directional diffuse lighting with per-face normals.
- [ ] Physically based rendering.
- [ ] Forward+ rendering path.
- [ ] Deferred rendering path.
- [x] Multiple light types (directional and point lights).
- [ ] Shadow mapping and real-time shadows.
- [ ] Environment lighting.
- [ ] Reflections and post-processing.
- [ ] Frustum and occlusion culling.
- [ ] Level-of-detail system.
- [ ] Cel shading and toon materials.
- [ ] CPU/GPU performance profiling.
- [ ] Optional upscaling integrations.
- [ ] Evaluate ray tracing and advanced global illumination.

**Exit goal:** A representative 3D scene runs with measurable performance on initial target hardware.

## Phase 5 — Editor foundation

- [ ] Integrate Qt 6.
- [ ] Establish the editor application structure.
- [ ] Project management.
- [ ] Scene hierarchy.
- [ ] Inspector and property editing.
- [ ] Custom rendering viewport.
- [ ] Transform gizmos and editor camera controls.
- [ ] Selected Dear ImGui debugging tools.
- [ ] Save and load workflows.
- [ ] Review Qt module licensing and deployment requirements.

**Exit goal:** Create a project and edit a basic scene.

## Phase 6 — Asset pipeline and Asset Studio

- [ ] Asset database.
- [ ] Import and reimport workflows.
- [ ] Asset metadata and dependency tracking.
- [ ] Resource caching.
- [ ] Texture import and processing.
- [ ] Model import.
- [ ] Mesh inspection and editing.
- [ ] Material editor.
- [ ] Texture editing tools.
- [ ] Asset validation and diagnostics.

**Exit goal:** Import, organize, inspect, and use common game assets.

## Phase 7 — Physics

- [ ] Define the engine physics abstraction.
- [ ] Evaluate Jolt Physics, including its current license and requirements.
- [ ] Integrate an initial physics backend.
- [ ] Rigid bodies and collision shapes.
- [ ] Collision queries.
- [ ] Character controllers.
- [ ] Joints and constraints.
- [ ] Physics debugging visualization.
- [ ] Physics profiling.
- [ ] Investigate determinism and networking requirements.

**Exit goal:** Simulate common physics interactions in a test scene.

## Phase 8 — Animation and rigging

- [ ] Skeleton representation.
- [ ] Skeletal meshes and skinning.
- [ ] Animation clips and playback.
- [ ] Animation blending.
- [ ] Animation state machines.
- [ ] Retargeting.
- [ ] Humanoid rigging workflows.
- [ ] Animal and creature rigging workflows.
- [ ] Automatic rigging research.
- [ ] Manual rig correction tools.
- [ ] Animation timeline and editing.
- [ ] Motion-capture import.
- [ ] Live-capture device plugin interface.
- [ ] Facial animation and capture.

**Exit goal:** Rig and animate humanoid and non-humanoid characters.

## Phase 9 — Audio Studio

- [ ] Audio backend abstraction.
- [ ] Audio resource management.
- [ ] Playback and mixing.
- [ ] Audio buses and routing.
- [ ] Spatial and environmental audio.
- [ ] Interactive sound systems.
- [ ] Audio editing tools.
- [ ] Composition and mixing workflows.
- [ ] Audio profiling.
- [ ] Voice communication architecture.
- [ ] Proximity voice.

**Exit goal:** A game can play, mix, and spatialize audio with useful editor controls.

## Phase 10 — UI system

- [ ] UI rendering layer.
- [ ] Widget and component model.
- [ ] Layout system.
- [ ] Input and interaction.
- [ ] Themes and styling.
- [ ] Reusable components.
- [ ] Visual UI designer.
- [ ] Responsive layouts.
- [ ] 2D interface support.
- [ ] 3D world-space UI.
- [ ] VR UI foundations.
- [ ] UI debugging tools.

**Exit goal:** Build a responsive game menu and use it at runtime.

## Phase 11 — Gameplay framework and visual scripting

- [ ] Hybrid GameObject and ECS architecture.
- [ ] Component lifecycle.
- [ ] Scene and prefab workflows.
- [ ] Gameplay event system.
- [ ] Native C++ gameplay API.
- [ ] Visual scripting graph and node model.
- [ ] Graph execution and debugging.
- [ ] Reusable gameplay nodes.
- [ ] Graph serialization and versioning.
- [ ] Evaluate visual scripting performance.

**Exit goal:** Build a small playable game using native C++ and visual scripting.

## Phase 12 — AI-assisted development

- [ ] AI provider abstraction.
- [ ] Local and cloud provider support.
- [ ] Secure credential storage.
- [ ] Project context and code indexing.
- [ ] AI-assisted C++ generation.
- [ ] AI-assisted visual graph generation.
- [ ] Natural-language gameplay creation.
- [ ] Change review and approval workflow.
- [ ] Optional autonomous workflows with explicit opt-in.
- [ ] Snapshots and rollback.
- [ ] Build and test validation.
- [ ] Tool permission boundaries.

**Exit goal:** The assistant can propose, explain, and validate project changes.

## Phase 13 — Multiplayer and networking

- [ ] Network abstraction.
- [ ] Client and server architecture.
- [ ] Serialization and replication.
- [ ] Server-authoritative gameplay.
- [ ] Client prediction.
- [ ] Reconciliation and interpolation.
- [ ] Lag compensation.
- [ ] Dedicated-server mode.
- [ ] Community-hosted servers.
- [ ] Peer-to-peer options where appropriate.
- [ ] Interest management.
- [ ] Large-world networking research.
- [ ] Load testing and profiling.
- [ ] Distributed simulation research.

Long-term ambition: support large multiplayer experiences, potentially 1,000+ simultaneous players, through distributed infrastructure and extensive testing. This is not an initial-release guarantee.

**Exit goal:** A multiplayer prototype supports stable authoritative gameplay and repeatable network tests.

## Phase 14 — Plugins and modding

- [ ] Versioned public plugin API.
- [ ] Plugin discovery and loading.
- [ ] Dependency management.
- [ ] Editor extension support.
- [ ] Runtime extension support.
- [ ] Plugin enable/disable controls.
- [ ] Data-only mod packages.
- [ ] Sandboxed gameplay mod APIs.
- [ ] Runtime permission model.
- [ ] Package validation.
- [ ] Archive path-traversal protection.
- [ ] File-size and decompression limits.
- [ ] Integrity hashes.
- [ ] Multiplayer mod allowlists.
- [ ] Explicit approval for trusted native extensions.
- [ ] Reporting and quarantine workflows.

**Exit goal:** Data-only mods and approved plugins can be used with clear security boundaries.

## Phase 15 — VR

- [ ] VR platform abstraction.
- [ ] Evaluate PC VR support.
- [ ] Standalone VR performance targets.
- [ ] Stereoscopic rendering.
- [ ] Head and controller tracking.
- [ ] VR input abstraction.
- [ ] VR interaction framework.
- [ ] VR UI.
- [ ] VR performance profiling.
- [ ] Comfort and accessibility settings.

**Exit goal:** A sample VR project runs on a supported target.

## Phase 16 — Platform expansion

- [ ] Windows runtime and editor.
- [ ] Linux runtime and editor.
- [ ] macOS runtime and editor.
- [ ] Android export.
- [ ] iOS export.
- [ ] Web export investigation and implementation.
- [ ] PC VR targets.
- [ ] Standalone VR targets.
- [ ] Console feasibility review.
- [ ] Homebrew feasibility review.
- [ ] Platform build and packaging tools.

Console targets depend on SDK availability, licensing, and platform-holder requirements. Homebrew support depends on what each platform and community toolchain actually permits.

**Exit goal:** Each supported target has a documented, repeatable build and deployment workflow.

## Phase 17 — Integrated creation environment

- [ ] Integrate Asset Studio workflows.
- [ ] Integrate rigging and animation tools.
- [ ] Integrate Audio Studio workflows.
- [ ] Integrate UI design tools.
- [ ] Integrate motion-capture workflows.
- [ ] Improve editor usability and consistency.
- [ ] Add project templates.
- [ ] Add sample projects.
- [ ] Improve documentation and tutorials.

**Exit goal:** A small game can be created primarily inside the Katz Engine environment.

## Phase 18 — Production readiness

- [ ] Performance benchmarks.
- [ ] Stability testing.
- [ ] Memory and resource leak testing.
- [ ] Security review.
- [ ] Dependency and license audit.
- [ ] Cross-platform testing.
- [ ] Editor usability testing.
- [ ] API stability policy.
- [ ] Upgrade and migration workflows.
- [ ] User and developer documentation.
- [ ] Example projects.
- [ ] Release packaging.

**Exit goal:** A documented release can be built, tested, and used to develop a representative game.

---

## Milestone overview

| Milestone | Focus |
|---|---|
| M0 | Repository and development infrastructure |
| M1 | Core engine and platform foundation |
| M2 | Rendering abstraction and first renderer |
| M3 | Basic editor and scene workflow |
| M4 | Asset pipeline and physics |
| M5 | Animation and audio foundations |
| M6 | UI and gameplay framework |
| M7 | Visual scripting and AI assistant |
| M8 | Multiplayer foundation |
| M9 | Plugins and safe modding |
| M10 | VR foundations |
| M11 | Platform expansion |
| M12 | Integrated workflows and production readiness |

Milestones are ordered by dependency and engineering readiness, not by promised delivery dates.

## Current development status

**Current target: Phase 4 — Graphics and renderer.**

The engine now has a working C++20/CMake foundation, core and platform
systems, an RHI with a Vulkan implementation, and a windowed 3D runtime.
The current test suite contains 31 registered tests.

Implemented baseline:

- [x] Core lifecycle, logging, filesystem/resource and job-system foundations.
- [x] GLFW window, keyboard input, cursor-mode API and Linux runtime.
- [x] Camera, transforms, camera movement and keyboard look controls.
- [x] Vulkan buffers, textures, descriptors, pipelines and render targets.
- [x] Window surface, swapchain presentation, resize handling and depth testing.
- [x] Runtime cube mesh, material, camera uniforms and object uniforms.

Current graphics work:

- [x] Basic directional diffuse lighting using per-face surface normals.
- [x] Configurable light and material parameters.
- [x] Multiple light types (directional and point lights).
- [ ] Shadow mapping.
- [ ] Physically based rendering.

Directional and point-light rendering, configurable lighting parameters, and
per-face diffuse shading have passed runtime shader compilation, automated tests,
and visual inspection. Shadow mapping remains outstanding.

## Architectural decisions to validate

Prototype and evaluate these decisions before permanent adoption:

- Rendering backend and RHI design.
- Physics backend and license.
- Qt modules and deployment obligations.
- Asset formats and import libraries.
- Audio backend.
- VR abstractions.
- Networking architecture.
- Plugin ABI and versioning strategy.

**Guiding idea:** Build a strong, fast, modular foundation first. Expand without sacrificing performance or flexibility.
