// Draw-data digest of the ImPlot demo, built with Dear ImGui and ImPlot but with no backend.
//
// It renders every ImPlot demo section in a window of its own for a fixed number of frames, with a fixed display size, a
// fixed delta time, a fixed random seed and a fixed clock, then hashes the draw data of the final frame (vertices, indices,
// clip rects, texture ids) with FNV-1a, one hash per section. A second run feeds scripted mouse input to the legend and hashes
// every frame of each step. Two builds that print the same lines draw the same pixels: CI uses that to check that a change
// meant to move or extract code did not change what ImPlot draws.
//
// Usage: digest_implot [--frames N] [--verbose]   (--verbose prints the vertex count of each section to stderr)
// Output: one "<name> <hash>" line per section, "total <hash>", then the same for the scripted run ("script_legend_*").
// Warnings (a section taller than its window, a scripted step that did not do what it should) go to stderr.
//
// Build it with -DIMPLOT_BUILD_VERIFY_TOOLS=ON (see CMakeLists.txt). digest_time.c fixes the clock; the hashes are stable for
// one compiler, one ImGui version and one machine, and may differ between compilers, so compare like with like.

#include "imgui.h"
#include "imgui_internal.h"
#include "implot.h"
#include "implot_internal.h"
#include "verify_common.h"
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//-----------------------------------------------------------------------------
// Demo sections
//-----------------------------------------------------------------------------

// A demo that the library under test does not have (a base without a newly added demo) is a null pointer here, not a link error.
#if defined(__GNUC__)
#define DIGEST_WEAK __attribute__((weak))
#else
#define DIGEST_WEAK
#endif

#define DIGEST_DEMOS(X)                                                                                                  \
    X(Help) X(Config) X(LinePlots) X(FilledLinePlots) X(ShadedPlots) X(ScatterPlots) X(BubblePlots) X(PolygonPlots)     \
    X(StairstepPlots) X(BarPlots) X(BarGroups) X(BarStacks) X(ErrorBars) X(StemPlots) X(InfiniteLines) X(PieCharts)     \
    X(Heatmaps) X(Histogram) X(Histogram2D) X(DigitalPlots) X(Images) X(RealtimePlots) X(MarkersAndText) X(NaNValues)   \
    X(PerIndexColors) X(LogScale) X(SymmetricLogScale) X(TimeScale) X(CustomScale) X(MultipleAxes) X(LinkedAxes)        \
    X(AxisConstraints) X(EqualAxes) X(AutoFittingData) X(SubplotsSizing) X(SubplotItemSharing) X(SubplotAxisLinking)   \
    X(LegendOptions) X(DragPoints) X(DragLines) X(DragRects) X(Querying) X(Annotations) X(Tags) X(DragAndDrop)          \
    X(Tables) X(ItemStylingAndSpec) X(OffsetAndStride) X(CustomDataAndGetters) X(TickLabels) X(CustomStyles)            \
    X(CustomRendering) X(LegendPopups) X(ColormapWidgets) X(CustomPlottersAndTooltips)

namespace ImPlot {
#define DIGEST_DECLARE(name) void Demo_##name() DIGEST_WEAK;
DIGEST_DEMOS(DIGEST_DECLARE)
#undef DIGEST_DECLARE
} // namespace ImPlot

static void ShowStyleEditorSection() { ImPlot::ShowStyleEditor(); }
static void ShowDemoWindowSection()  { ImPlot::ShowDemoWindow(); }
static void ShowMetricsSection()     { ImPlot::ShowMetricsWindow(); }

struct Section
{
    const char* Name;
    void (*Func)();
    const char* Window; // name of the window the section draws into (child windows are "<Window>/...")
    bool OwnWindow;     // the function opens its own window, so it is called outside of the wrapper window
};

static const Section Sections[] = {
#define DIGEST_ENTRY(name) { "Demo_" #name, ImPlot::Demo_##name, "Demo_" #name, false },
    DIGEST_DEMOS(DIGEST_ENTRY)
#undef DIGEST_ENTRY
    { "ShowStyleEditor", ShowStyleEditorSection, "ShowStyleEditor", false },
    { "ShowDemoWindow",  ShowDemoWindowSection,  "ImPlot Demo",     true  },
    { "ShowMetricsWindow", ShowMetricsSection,   "ImPlot Metrics",  true  },
};
static const int SectionCount = (int)(sizeof(Sections) / sizeof(Sections[0]));

// Skipped demos: none. The ones that depend on the clock or on rand() are made repeatable instead: the clock is replaced by
// digest_time.c, ImGui::GetTime() only advances with the fixed delta time, and srand() is called before every section.
//   - Config and Time Scale read time(nullptr) to plot "now".
//   - Heatmaps seeds srand() with ImGui::GetTime() on each frame; Scatter, Bubble, Per-Index Colors and Polygon use rand().
//   - Time Scale's "Generate Huge Data (~500MB!)" button is never pressed.

static const float WindowWidth  = 900.0f;
static const float WindowHeight = 3600.0f; // tall enough for the longest section, so that no section is clipped
static const ImGuiWindowFlags WindowFlags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar
                                          | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing
                                          | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav;

//-----------------------------------------------------------------------------
// Hashing
//-----------------------------------------------------------------------------

struct Fnv
{
    ImU64 State;
    Fnv() : State(14695981039346656037ULL) {}
    void Bytes(const void* data, size_t size)
    {
        const unsigned char* p = (const unsigned char*)data;
        for (size_t i = 0; i < size; ++i)
            State = (State ^ p[i]) * 1099511628211ULL;
    }
    void U32(ImU32 v)   { Bytes(&v, sizeof(v)); }
    void U64(ImU64 v)   { Bytes(&v, sizeof(v)); }
    void Float(float v) { Bytes(&v, sizeof(v)); }
};

static void HashDrawList(Fnv& h, const ImDrawList* list)
{
    h.U32((ImU32)list->VtxBuffer.Size);
    h.Bytes(list->VtxBuffer.Data, (size_t)list->VtxBuffer.Size * sizeof(ImDrawVert)); // pos, uv and col
    h.U32((ImU32)list->IdxBuffer.Size);
    h.Bytes(list->IdxBuffer.Data, (size_t)list->IdxBuffer.Size * sizeof(ImDrawIdx));
    h.U32((ImU32)list->CmdBuffer.Size);
    for (int i = 0; i < list->CmdBuffer.Size; ++i)
    {
        const ImDrawCmd& cmd = list->CmdBuffer[i];
        h.Float(cmd.ClipRect.x); h.Float(cmd.ClipRect.y); h.Float(cmd.ClipRect.z); h.Float(cmd.ClipRect.w);
#if IMGUI_VERSION_NUM >= 19200
        h.U64((ImU64)(intptr_t)cmd.GetTexID());
#else
        h.U64((ImU64)(intptr_t)cmd.TextureId);
#endif
        h.U32(cmd.VtxOffset);
        h.U32(cmd.IdxOffset);
        h.U32(cmd.ElemCount);
        h.U32(cmd.UserCallback != nullptr ? 1u : 0u); // the pointer itself changes between runs
    }
}

static void HashDrawData(Fnv& h, const ImDrawData* data)
{
    h.U32((ImU32)data->CmdListsCount);
    for (int i = 0; i < data->CmdListsCount; ++i)
        HashDrawList(h, data->CmdLists[i]);
}

static void PrintLine(const char* name, const Fnv& h)
{
    printf("%s %016llx\n", name, (unsigned long long)h.State);
}

//-----------------------------------------------------------------------------
// Frames
//-----------------------------------------------------------------------------

static void BeginFrame()
{
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
}

static void EndFrame()
{
    ImGui::Render();
    VerifyUpdateTextures();
}

static void NoMouse()
{
    ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
}

static bool BeginSectionWindow(const char* name)
{
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(WindowWidth, WindowHeight), ImGuiCond_Always);
    return ImGui::Begin(name, nullptr, WindowFlags);
}

// The section a window belongs to, from its name: the section's own window, or one of its child windows.
static int SectionOfWindow(const char* window_name)
{
    for (int i = 0; i < SectionCount; ++i)
    {
        const size_t len = strlen(Sections[i].Window);
        if (strncmp(window_name, Sections[i].Window, len) == 0 && (window_name[len] == '\0' || window_name[len] == '/'))
            return i;
    }
    return -1;
}

//-----------------------------------------------------------------------------
// Demo digest
//-----------------------------------------------------------------------------

static void RunDemos(int frames, bool verbose)
{
    VerifyCreateContexts(WindowWidth, WindowHeight);

    for (int frame = 0; frame < frames; ++frame)
    {
        NoMouse();
        BeginFrame();
        for (int i = 0; i < SectionCount; ++i)
        {
            const Section& section = Sections[i];
            if (section.Func == nullptr)
            {
                if (frame == 0)
                    fprintf(stderr, "warning: %s does not exist in this ImPlot\n", section.Name);
                continue;
            }
            srand(0);
            if (section.OwnWindow)
                section.Func();
            else if (BeginSectionWindow(section.Window))
            {
                section.Func();
                if (frame == frames - 1 && ImGui::GetScrollMaxY() > 0.0f)
                    fprintf(stderr, "warning: %s is taller than its window, the part below is not drawn\n", section.Name);
                ImGui::End();
            }
            else
                ImGui::End();
        }
        EndFrame();
    }

    // Final frame: map each draw list to the section of the window that owns it.
    const ImDrawData* data = ImGui::GetDrawData();
    ImGuiContext& g = *ImGui::GetCurrentContext();
    Fnv per_section[SectionCount + 1];
    bool used[SectionCount + 1] = {};
    int vertices[SectionCount + 1] = {};
    Fnv total;
    total.U32((ImU32)data->CmdListsCount);
    for (int n = 0; n < data->CmdListsCount; ++n)
    {
        int section = SectionCount; // lists that belong to no section (popups, tooltips, foreground lists)
        for (int w = 0; w < g.Windows.Size; ++w)
        {
            if (g.Windows[w]->DrawList == data->CmdLists[n])
            {
                const int s = SectionOfWindow(g.Windows[w]->Name);
                if (s >= 0)
                    section = s;
                break;
            }
        }
        HashDrawList(per_section[section], data->CmdLists[n]);
        HashDrawList(total, data->CmdLists[n]);
        used[section] = true;
        vertices[section] += data->CmdLists[n]->VtxBuffer.Size;
    }
    for (int i = 0; i < SectionCount; ++i)
    {
        if (Sections[i].Func == nullptr)
            continue;
        PrintLine(Sections[i].Name, per_section[i]);
        if (verbose)
            fprintf(stderr, "%s: %d vertices\n", Sections[i].Name, vertices[i]);
    }
    if (used[SectionCount])
        PrintLine("other", per_section[SectionCount]);
    PrintLine("total", total);

    VerifyDestroyContexts();
}

//-----------------------------------------------------------------------------
// Scripted legend input
//-----------------------------------------------------------------------------

// Two plots in one window: A has four items in a legend inside the plot (hover, click to hide, context menu), B has more entries
// than fit in its legend (scroll). Mouse positions come from the legend rectangles of the previous frame.

struct ScriptState
{
    ImRect LegendA;         // visible legend rectangle of plot A
    ImRect LegendB;
    bool   BetaHovered;     // legend entry "Beta" hovered
    bool   BetaHidden;
    int    LegendFlagsA;
    float  ScrollB;
    ScriptState() : BetaHovered(false), BetaHidden(false), LegendFlagsA(0), ScrollB(0.0f) {}
};

static void ScriptFrame(ScriptState& s)
{
    static double xs[100], ys[4][100];
    static bool init = false;
    if (!init)
    {
        for (int i = 0; i < 100; ++i)
        {
            xs[i] = i / 99.0;
            for (int k = 0; k < 4; ++k)
                ys[k][i] = 0.2 * (k + 1) * (1.0 + 0.5 * (double)((i * (k + 3)) % 17) / 17.0);
        }
        init = true;
    }

    BeginSectionWindow("script_legend");
    if (ImPlot::BeginPlot("Legend A", ImVec2(-1, 200)))
    {
        ImPlot::SetupLegend(ImPlotLocation_NorthEast);
        ImPlot::PlotLine("Alpha", xs, ys[0], 100);
        ImPlot::PlotLine("Beta",  xs, ys[1], 100);
        ImPlot::PlotLine("Gamma", xs, ys[2], 100);
        ImPlot::PlotLine("Delta", xs, ys[3], 100);
        s.BetaHovered = ImPlot::IsLegendEntryHovered("Beta");
        s.BetaHidden  = ImPlot::IsItemHidden("Beta");
        ImPlot::EndPlot();
        const ImPlotPlot* plot = ImPlot::GetPlot("Legend A");
        s.LegendA      = plot->Items.Legend.RectClamped;
        s.LegendFlagsA = plot->Items.Legend.Flags;
    }
    if (ImPlot::BeginPlot("Legend B", ImVec2(-1, 130)))
    {
        ImPlot::SetupLegend(ImPlotLocation_NorthWest);
        char label[16];
        for (int i = 0; i < 20; ++i)
        {
            snprintf(label, sizeof(label), "Entry %02d", i);
            ImPlot::PlotDummy(label);
        }
        ImPlot::EndPlot();
        const ImPlotPlot* plot = ImPlot::GetPlot("Legend B");
        s.LegendB = plot->Items.Legend.RectClamped;
        s.ScrollB = plot->Items.Legend.Scroll.y;
    }
    ImGui::End();
}

// On the icon of the i-th entry of a vertical legend that is not scrolled.
static ImVec2 LegendEntryPos(const ImRect& legend, int i)
{
    const ImPlotStyle& style = ImPlot::GetStyle();
    const float height = ImGui::GetTextLineHeight();
    return ImVec2(legend.Min.x + style.LegendInnerPadding.x + 0.5f * height,
                  legend.Min.y + style.LegendInnerPadding.y + ((float)i + 0.5f) * (height + style.LegendSpacing.y));
}

// On the legend background, between its top edge and the first entry: only there a right click opens the legend menu.
static ImVec2 LegendBackgroundPos(const ImRect& legend)
{
    return ImVec2(legend.GetCenter().x, legend.Min.y + 0.5f * ImPlot::GetStyle().LegendInnerPadding.y);
}

// Where the "Outside" check box of the legend context menu is, from the position of the popup window.
static bool LegendMenuOutsidePos(ImVec2* pos)
{
    ImGuiContext& g = *ImGui::GetCurrentContext();
    if (g.OpenPopupStack.Size == 0 || g.OpenPopupStack[0].Window == nullptr)
        return false;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float frame = ImGui::GetFrameHeight();
    const float y = style.WindowPadding.y + ImGui::GetTextLineHeight() + style.ItemSpacing.y // "Legend"
                  + 1.0f + style.ItemSpacing.y                                               // separator
                  + frame + style.ItemSpacing.y                                              // "Show"
                  + 0.5f * frame;                                                            // "Outside"
    const ImVec2 origin = g.OpenPopupStack[0].Window->Pos;
    *pos = ImVec2(origin.x + style.WindowPadding.x + 0.5f * frame, origin.y + y);
    return true;
}

static bool PopupOpen()
{
    return ImGui::GetCurrentContext()->OpenPopupStack.Size > 0;
}

struct ScriptStep
{
    const char* Name;
    int         Frames;
};

static const ScriptStep ScriptSteps[] = {
    { "idle",          10 },
    { "hover",          6 }, // hover "Beta": the item is highlighted
    { "click_hide",     6 }, // click it: the item is hidden
    { "hover_hidden",   6 }, // hover "Gamma" while "Beta" is hidden
    { "click_show",     6 }, // click "Beta" again: shown
    { "menu_open",      6 }, // right-click the legend background: the legend menu opens
    { "menu_click",     6 }, // click "Outside" in the menu: the legend moves out of the plot
    { "menu_close",     6 }, // click on the plot: the menu closes
    { "scroll_hover",   6 }, // hover the legend of plot B
    { "scroll_down",    8 }, // wheel down: the legend scrolls
    { "scroll_up",      8 }, // wheel up
    { "hover_out",      6 }, // mouse away: nothing hovered
};
static const int ScriptStepCount = (int)(sizeof(ScriptSteps) / sizeof(ScriptSteps[0]));

static void ScriptWarn(const char* step, const char* what)
{
    fprintf(stderr, "warning: script_legend_%s: %s\n", step, what);
}

// Feeds the input of one frame of one step.
static void ScriptInput(int step, int frame, const ScriptState& s, ImVec2* menu_target)
{
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 background = LegendBackgroundPos(s.LegendA);
    const ImVec2 beta       = LegendEntryPos(s.LegendA, 1);
    const ImVec2 gamma      = LegendEntryPos(s.LegendA, 2);
    switch (step)
    {
    case 0: if (frame == 0) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); break;
    case 1: if (frame == 0) io.AddMousePosEvent(beta.x, beta.y); break;
    case 2: if (frame == 0) io.AddMouseButtonEvent(0, true); if (frame == 2) io.AddMouseButtonEvent(0, false); break;
    case 3: if (frame == 0) io.AddMousePosEvent(gamma.x, gamma.y); break;
    case 4: if (frame == 0) io.AddMousePosEvent(beta.x, beta.y);
            if (frame == 1) io.AddMouseButtonEvent(0, true);
            if (frame == 3) io.AddMouseButtonEvent(0, false); break;
    case 5: if (frame == 0) io.AddMousePosEvent(background.x, background.y);
            if (frame == 1) io.AddMouseButtonEvent(1, true);
            if (frame == 3) io.AddMouseButtonEvent(1, false); break;
    case 6: if (frame == 0 && LegendMenuOutsidePos(menu_target)) io.AddMousePosEvent(menu_target->x, menu_target->y);
            if (frame == 1) io.AddMouseButtonEvent(0, true);
            if (frame == 3) io.AddMouseButtonEvent(0, false); break;
    case 7: if (frame == 0) io.AddMousePosEvent(s.LegendA.Min.x - 120.0f, s.LegendA.Min.y);
            if (frame == 1) io.AddMouseButtonEvent(0, true);
            if (frame == 3) io.AddMouseButtonEvent(0, false); break;
    case 8: if (frame == 0) { const ImVec2 c = s.LegendB.GetCenter(); io.AddMousePosEvent(c.x, c.y); } break;
    case 9: if (frame == 0 || frame == 2) io.AddMouseWheelEvent(0.0f, -1.0f); break;
    case 10: if (frame == 0 || frame == 2) io.AddMouseWheelEvent(0.0f, 1.0f); break;
    case 11: if (frame == 0) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); break;
    default: break;
    }
}

static void RunLegendScript()
{
    VerifyCreateContexts(WindowWidth, 600.0f);
    ScriptState state;
    ImVec2 menu_target(0, 0);

    // Settle: the legend rectangles are only known after a few frames.
    for (int i = 0; i < 10; ++i)
    {
        NoMouse();
        BeginFrame();
        ScriptFrame(state);
        EndFrame();
    }

    Fnv total;
    float scroll_after_down = 0.0f;
    for (int step = 0; step < ScriptStepCount; ++step)
    {
        Fnv h;
        for (int frame = 0; frame < ScriptSteps[step].Frames; ++frame)
        {
            ScriptInput(step, frame, state, &menu_target);
            BeginFrame();
            ScriptFrame(state);
            EndFrame();
            HashDrawData(h, ImGui::GetDrawData());
        }

        const char* name = ScriptSteps[step].Name;
        if (step == 1 && !state.BetaHovered)                     ScriptWarn(name, "the Beta legend entry is not hovered");
        if (step == 2 && !state.BetaHidden)                      ScriptWarn(name, "the Beta item is not hidden");
        if (step == 4 && state.BetaHidden)                       ScriptWarn(name, "the Beta item is still hidden");
        if (step == 5 && !PopupOpen())                           ScriptWarn(name, "the legend menu did not open");
        if (step == 6 && !(state.LegendFlagsA & ImPlotLegendFlags_Outside)) ScriptWarn(name, "the Outside check box was not clicked");
        if (step == 7 && PopupOpen())                            ScriptWarn(name, "the legend menu did not close");
        if (step == 9)  { scroll_after_down = state.ScrollB; if (state.ScrollB == 0.0f) ScriptWarn(name, "the legend did not scroll"); }
        if (step == 10 && state.ScrollB == scroll_after_down)    ScriptWarn(name, "the legend did not scroll back");

        char line[64];
        snprintf(line, sizeof(line), "script_legend_%s", name);
        PrintLine(line, h);
        total.U64(h.State);
    }
    PrintLine("script_legend_total", total);

    VerifyDestroyContexts();
}

//-----------------------------------------------------------------------------

int main(int argc, char** argv)
{
    int frames = 120;
    bool verbose = false;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
            frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--verbose") == 0)
            verbose = true;
        else
        {
            fprintf(stderr, "usage: %s [--frames N] [--verbose]\n", argv[0]);
            return 1;
        }
    }
    RunDemos(frames, verbose);
    RunLegendScript();
    return 0;
}
