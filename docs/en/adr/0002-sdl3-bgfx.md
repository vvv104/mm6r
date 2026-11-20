# ADR-0002. SDL3 + bgfx

- **Status:** accepted
- **Date:** 2026-11-20

## Context

We need Windows, Linux and macOS; a modern renderer (PBR, shadows, skeletal animation); a small team. Options considered: our own Vulkan, OpenGL 4.6, bgfx.

## Decision

SDL3 for the window, input and platform; bgfx as the rendering abstraction over Vulkan, D3D12 and Metal.

## Consequences

- One rendering codebase for three OSes; macOS runs via Metal.
- Shaders in the bgfx dialect (`.sc`), compiled with `shaderc` during the build.
- The abstraction's limitations (no direct access to some Vulkan features) are acceptable for the project's visual level.
