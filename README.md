# Katz Engine

**Performance without unnecessary limitations.**

Katz Engine is an open-source, modular 2D and 3D game engine written primarily in C++. Its goal is to provide a high-performance, flexible development environment for games ranging from realistic 3D experiences to anime-inspired and cel-shaded visuals.

> **Project status:** Early development and architecture planning. The capabilities described here are goals, not claims that they are already implemented.

## Vision

Katz Engine aims to become a complete game-development platform with an integrated editor and creation environment.

Long-term goals include:

- High-performance 2D and 3D rendering.
- Realistic and stylized graphics, including cel shading.
- An integrated desktop editor.
- Modeling, mesh, material, and texture tools.
- Automatic and manual rigging and animation for humanoids, animals, and other creatures.
- Motion-capture import and live-capture integrations, including facial capture.
- An integrated Audio Studio.
- A complete visual UI designer for 2D, 3D, and VR interfaces.
- Native C++ gameplay development and visual scripting.
- AI-assisted game development.
- Multiplayer, dedicated-server, and large-world networking foundations.
- Extensible editor/runtime plugins and secure modding.
- Desktop, mobile, web, and VR targets, with console/homebrew support where permitted and practical.

## Principles

### Performance first

Performance is a core design requirement. The engine should prioritize efficient rendering, multithreading, sensible memory management, resource streaming, culling, profiling, and scalable quality settings.

Upscaling technologies should be optional enhancements, not substitutes for optimization.

### Flexible graphics

Planned renderer capabilities include:

- Physically based rendering.
- Forward+ and deferred rendering paths.
- Real-time lighting and shadows.
- Cel shading and toon rendering.
- Reflections and post-processing.
- Optional ray tracing and advanced global illumination.
- Optional FSR, DLSS, and XeSS integrations where supported.

Advanced features should remain optional when their cost is unsuitable for a target device.

### Integrated creation workflows

The aim is to reduce unnecessary dependence on separate applications. Katz Engine should eventually provide tools for modeling, materials, animation, audio, UI design, and motion-capture workflows, while retaining support for importing assets created elsewhere.

Automatic workflows should be paired with manual controls and correction tools.

## Technology direction

| Area | Planned direction |
|---|---|
| Main language | C++20 baseline |
| Additional language features | Selective C++23 where supported |
| Build system | CMake |
| Main editor interface | Qt 6 |
| Selected debugging/profiling UI | Dear ImGui |
| Rendering | Custom rendering abstraction / RHI |
| Initial rendering backend candidate | BGFX, under evaluation |
| Physics candidate | Jolt Physics, under evaluation |
| Gameplay architecture | Hybrid GameObject and ECS approach |
| Gameplay authoring | Native C++ and visual scripting |
| Development tools | Optional Python |

These are directions and candidates, not all finalized dependencies. Each dependency must be evaluated for technical fit, maintenance, platform coverage, and license obligations before adoption.

Qt is intended for the editor, not as a required runtime dependency of shipped games. Qt modules and deployment options require individual license review.

## Architecture

The engine is intended to have a small, stable core surrounded by replaceable modules, including:

- Rendering.
- Physics.
- Audio.
- Animation.
- Networking.
- Input.
- UI.
- Asset management.
- Editor tools.
- AI integration.

Dynamic loading should be supported where practical; static linking must remain possible for targets that require it.

The gameplay model is planned as a hybrid of familiar GameObject workflows and ECS capabilities, allowing approachable authoring alongside data-oriented systems where beneficial.

## Editor

The desktop editor is planned for Linux, Windows, and macOS. The proposed architecture combines Qt 6 for the main application interface, a custom rendering viewport, and selected Dear ImGui debugging/profiling tools.

Planned editor features include project and scene management, hierarchy and inspectors, transform tools, asset workflows, visual scripting, profiling, build/export management, and plugin management.

Qt is an editor dependency only; exported games should not need Qt merely because the editor uses it.

## Asset Studio

Planned integrated creation tools include:

- 3D modeling and mesh editing.
- Material and texture authoring.
- Skeleton creation and rigging.
- Automatic rigging with manual correction.
- Animation authoring, editing, blending, and retargeting.
- Humanoid, animal, and creature workflows.
- Motion-capture import and live-capture device plugins.
- Facial animation and facial motion-capture workflows.

## Audio Studio

The planned audio environment covers both game audio and production workflows:

- Audio editing and composition.
- Mixing, buses, and routing.
- 3D spatial and environmental audio.
- Interactive sound systems.
- Audio profiling and debugging.
- Voice communication and proximity voice.

## UI system

The UI system should provide a visual designer, reusable widgets, themes, responsive layouts, 2D interfaces, 3D world-space interfaces, runtime creation, and VR menus/interactions.

## AI-assisted development

AI is intended to help developers create and modify real project systems, rather than being a disconnected chat window.

Possible workflows include generating a gameplay system from a natural-language request, adding a weapon to an inventory, or proposing a character movement behavior. The assistant should understand project context and support both native C++ and visual scripting.

Generated changes should remain inspectable and editable. Planned safeguards include explicit approval, optional autonomous operation, secure credential storage, snapshots/rollback, and build/test validation. Local and cloud providers should be supported through a provider-independent layer where practical.

## Physics and gameplay

Physics should sit behind a Katz Engine abstraction so the underlying library can be replaced. Jolt Physics is an initial candidate, subject to technical and license review.

Gameplay authoring should support both native C++ and visual scripting, with the hybrid GameObject/ECS approach.

## Multiplayer and networking

The intended use cases include cooperative, competitive, party, local multiplayer, open-world, and MMO-style games.

Planned capabilities include:

- Dedicated and community-hosted servers.
- Peer-to-peer options where appropriate.
- Server-authoritative simulation.
- Client prediction, interpolation, and reconciliation.
- Lag compensation.
- Interest management and distributed-world research.

Supporting 1,000+ simultaneous players is a long-term scalability ambition, not an initial-release guarantee. It would require distributed infrastructure, careful architecture, and extensive load testing.

## Plugins and modding

Plugins should be able to extend both the editor and exported games, using a versioned API and dependency management.

The modding model has three intended trust levels:

1. **Data-only mods:** assets and configuration; intended default.
2. **Sandboxed gameplay mods:** restricted scripting and approved APIs.
3. **Trusted native extensions:** explicitly installed and approved native code.

Native code is not sandboxed by default and must never execute silently just because a mod was downloaded.

Security goals include package validation, archive path-traversal protection, file/decompression limits, runtime permission checks, explicit reapproval for permission changes, integrity hashes, multiplayer mod allowlists, and reporting/quarantine workflows.

## Platform goals

Long-term targets include:

- Windows, Linux, and macOS.
- Android and iOS.
- Web.
- PC VR and standalone VR.
- Console and homebrew targets where supported toolchains, licensing, and platform requirements permit.

Platform support will be introduced incrementally. Some consoles require official SDK access, licensing, or platform-holder approval; support must not be assumed where lawful development access is unavailable.

## Open-source model

The intended project license is **Apache License 2.0**. The goal is to let developers create open-source and closed-source commercial games without engine royalties.

Third-party dependencies must be tracked separately, including their license texts, attribution, source, and redistribution obligations. The project should not claim a dependency is approved until that review is complete.

## Development environment

The initial development environment is Ubuntu 24.04 LTS, C++20, CMake, and Git. Build instructions will be added once the initial build system and dependency configuration exist.

## Planned repository structure

```text
Katz-Engine/
├── Engine/
├── Editor/
├── AssetStudio/
├── Tools/
├── ThirdParty/
├── Templates/
├── Documentation/
├── Samples/
├── Tests/
├── CMakeLists.txt
├── README.md
├── roadmap.md
└── LICENSE
```

## Development philosophy

Build a reliable foundation before ambitious high-level features. Keep systems modular, document architectural decisions, test important behavior, and use measurements rather than assumptions when optimizing.

**Build a strong foundation first. Then build the engine on top of it.**
