// Helpers shared by digest_implot.cpp and bench_items.cpp: an ImGui and ImPlot context with no backend.
// Only meant for the CI tools in this folder.

#pragma once
#include "imgui.h"
#include "implot.h"
#include <stdint.h>

// Creates the contexts as a headless backend would leave them: fixed display size, no ini or log file, a built font atlas.
static void VerifyCreateContexts(float width, float height)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(width, height);
    io.DeltaTime = 1.0f / 60.0f;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset; // like any real renderer, so that 16-bit indices work
    io.Fonts->Build();
}

static void VerifyDestroyContexts()
{
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
}

// Does what a renderer does after ImGui::Render() (ImGui 1.92 and later): gives the font atlas a texture id so that the draw
// commands carry a stable, non-null texture. Older ImGui versions have nothing to do.
static void VerifyUpdateTextures()
{
#if IMGUI_VERSION_NUM >= 19200
    ImVector<ImTextureData*>& textures = ImGui::GetPlatformIO().Textures;
    for (int i = 0; i < textures.Size; ++i)
    {
        ImTextureData* tex = textures[i];
        if (tex->Status == ImTextureStatus_WantCreate)
        {
            tex->SetTexID((ImTextureID)(intptr_t)(i + 1));
            tex->SetStatus(ImTextureStatus_OK);
        }
        else if (tex->Status == ImTextureStatus_WantUpdates)
            tex->SetStatus(ImTextureStatus_OK);
        else if (tex->Status == ImTextureStatus_WantDestroy && tex->UnusedFrames > 0)
        {
            tex->SetTexID(ImTextureID_Invalid);
            tex->SetStatus(ImTextureStatus_Destroyed);
        }
    }
#endif
}
