// Exercise the same legend APIs in a 2D plot and in a standalone item group.
#include "verify_common.h"
#include "implot_internal.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "Line %d: %s failed\n", __LINE__, #expr); exit(1); } } while (0)

static void VerifyLegend(bool standalone)
{
    ImPlotItemGroup items;
    for (int frame = 0; frame < 2; ++frame)
    {
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, frame == 0);
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(ImVec2(500, 400));
        CHECK(ImGui::Begin("Legend"));

        if (standalone)
        {
            CHECK(GImPlot->CurrentPlot == nullptr);
            GImPlot->CurrentItems = &items;
            items.ID = ImGui::GetID("Shared");
            ImGui::PushOverrideID(items.ID);
            ImPlot::RegisterOrGetItem("A", ImPlotItemFlags_None);
            ImGui::PopID();
        }
        else
        {
            CHECK(ImPlot::BeginPlot("Plot"));
            CHECK(!GImPlot->CurrentPlot->SetupLocked);
            if (frame == 0)
                CHECK(!ImPlot::IsLegendEntryHovered("Missing"));
            else
                CHECK(!ImPlot::BeginLegendPopup("Missing"));
            CHECK(GImPlot->CurrentPlot->SetupLocked);
            ImPlot::PlotDummy("A");
        }

        // Queries must use the group ID even under a different ImGui ID.
        ImPlotItem* item = GImPlot->CurrentItems->GetItemByIndex(0);
        ImGui::PushID("Controls");
        item->LegendHovered = true;
        CHECK(ImPlot::IsLegendEntryHovered("A"));
        CHECK(!ImPlot::IsLegendEntryHovered("Missing"));
        CHECK(!ImPlot::BeginDragDropSourceItem("A"));
        CHECK(!ImPlot::BeginDragDropTargetLegend());
        const bool popup = ImPlot::BeginLegendPopup("A");
        CHECK(popup == (frame == 1));
        if (popup)
        {
            CHECK(ImGui::IsPopupOpen(item->ID, ImGuiPopupFlags_AnyPopupLevel));
            ImGui::CloseCurrentPopup();
            ImPlot::EndLegendPopup();
        }
        ImGui::PopID();

        if (standalone)
            GImPlot->CurrentItems = nullptr;
        else
            ImPlot::EndPlot();
        ImGui::End();
        ImGui::Render();
        VerifyUpdateTextures();
    }
}

int main()
{
    VerifyCreateContexts(800, 600);
    VerifyLegend(false);
    VerifyLegend(true);
    VerifyDestroyContexts();
    return 0;
}
