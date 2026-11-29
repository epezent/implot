// Headless benchmark of ImPlot's heavy items, built with Dear ImGui and ImPlot but with no backend.
//
// It plots one item with a lot of data over a fixed number of frames and reports the CPU time per frame (NewFrame to Render,
// so it includes building the draw lists). Axis limits are fixed, so auto-fit does not add to the item's cost. Run it on a
// quiet machine, several times, on a base and a head build, and compare the "min" column: a change that is meant to be free
// should stay within about 2%. It is not run in CI, timing on shared runners is too noisy.
//
// Usage: bench_items [frames]    (default 300 frames per item, after 20 warm-up frames)
// Output: one line per item: "<name> <mean ms/frame> <min ms/frame>".

#include "imgui.h"
#include "implot.h"
#include "verify_common.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static const int LineCount    = 200000;
static const int ScatterCount = 20000;
static const int ShadedCount  = 200000;
static const int BarCount     = 20000;
static const int HeatmapSide  = 512;

static double Now()
{
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

struct Data
{
    double* Xs;
    double* Ys;
    double* Ys2;
    double* Heat;
    Data()
    {
        Xs   = new double[LineCount];
        Ys   = new double[LineCount];
        Ys2  = new double[LineCount];
        Heat = new double[HeatmapSide * HeatmapSide];
        for (int i = 0; i < LineCount; ++i)
        {
            Xs[i]  = (double)i / (double)(LineCount - 1);
            Ys[i]  = sin(40.0 * Xs[i]) + 0.1 * sin(2000.0 * Xs[i]);
            Ys2[i] = Ys[i] - 0.5;
        }
        for (int i = 0; i < HeatmapSide * HeatmapSide; ++i)
            Heat[i] = sin(0.01 * i) * cos(0.0007 * i);
    }
    ~Data() { delete[] Xs; delete[] Ys; delete[] Ys2; delete[] Heat; }
};

enum Item { Item_Line, Item_Scatter, Item_Shaded, Item_Bars, Item_Heatmap, Item_Count };
static const char* ItemNames[Item_Count] = { "PlotLine", "PlotScatter", "PlotShaded", "PlotBars", "PlotHeatmap" };

static void SubmitItem(Item item, const Data& d)
{
    switch (item)
    {
    case Item_Line:    ImPlot::PlotLine("line", d.Xs, d.Ys, LineCount); break;
    case Item_Scatter: ImPlot::PlotScatter("scatter", d.Xs, d.Ys, ScatterCount); break;
    case Item_Shaded:  ImPlot::PlotShaded("shaded", d.Xs, d.Ys, d.Ys2, ShadedCount); break;
    case Item_Bars:    ImPlot::PlotBars("bars", d.Xs, d.Ys, BarCount, 1.0 / BarCount); break;
    case Item_Heatmap: ImPlot::PlotHeatmap("heatmap", d.Heat, HeatmapSide, HeatmapSide, -1.0, 1.0, nullptr, ImPlotPoint(0, 0), ImPlotPoint(1, 1)); break;
    default: break;
    }
}

int main(int argc, char** argv)
{
    const int frames = argc > 1 ? atoi(argv[1]) : 300;
    const int warmup = 20;
    if (frames < 1)
    {
        fprintf(stderr, "usage: %s [frames]\n", argv[0]);
        return 1;
    }

    VerifyCreateContexts(1000.0f, 700.0f);
    Data data;

    for (int item = 0; item < Item_Count; ++item)
    {
        double sum = 0.0, min = 1e30;
        for (int frame = 0; frame < warmup + frames; ++frame)
        {
            const double t0 = Now();
            ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(1000, 700));
            ImGui::Begin("bench", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
            if (ImPlot::BeginPlot("##bench", ImVec2(-1, -1), ImPlotFlags_NoLegend | ImPlotFlags_NoMouseText))
            {
                ImPlot::SetupAxesLimits(0, 1, -1.5, 1.5, ImPlotCond_Always);
                SubmitItem((Item)item, data);
                ImPlot::EndPlot();
            }
            ImGui::End();
            ImGui::Render();
            VerifyUpdateTextures();
            const double ms = (Now() - t0) * 1000.0;
            if (frame >= warmup)
            {
                sum += ms;
                if (ms < min)
                    min = ms;
            }
        }
        printf("%s %.3f %.3f\n", ItemNames[item], sum / frames, min);
    }

    VerifyDestroyContexts();
    return 0;
}
