#include "CSJEditorUI.h"

#include <imgui.h>
#include <imgui_internal.h>

CSJEditorUI::CSJEditorUI() {
    m_pUiInfo = std::make_shared<CSJEditorUIInfo>();
}

CSJEditorUI::~CSJEditorUI() {

}

bool CSJEditorUI::initialize() {

    // create ImGui context.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigDockingAlwaysTabBar         = true;
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    return true;
}

void CSJEditorUI::renderUI() {
    if (!m_pUiInfo || !m_pUiInfo->window_system) {
        return ;
    }

    auto windowSize = m_pUiInfo->window_system->getWindowSize();
    if (windowSize[0] == 0 || windowSize[1] == 0) {
        return ;
    }

    DrawDockHost(windowSize[0], windowSize[1]);
    DrawPanels();
}

void CSJEditorUI::setRenderBackend(CSJEditorUIInfo *uiInfo) {
    if (uiInfo->render_system) {
        uiInfo->render_system->setWindowUIBackend(this);
    }

    m_pUiInfo->render_system = uiInfo->render_system;
    m_pUiInfo->window_system = uiInfo->window_system;
}

void CSJEditorUI::renderToolbar(float width) {
    float toolbarHeight = 0;//ImGui::GetTextLineHeight();//10.0f;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width, toolbarHeight), ImGuiCond_Always);

    // Keep the toolbar visually compact and without a title bar or scrollbar.
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));

    if (ImGui::Begin("##Toolbar", nullptr, flags)) {
        // Vertically center the labels within the 15-pixel toolbar.
        const float textHeight = ImGui::GetTextLineHeight();
        ImGui::SetCursorPosY((toolbarHeight - textHeight) * 0.5f);

        const char* entrances[] = { "About", "Effects", "Version" };
        const char* items[] = { "Threshold 1", "Threshold 2", "Threshold 3" };

        for (const char* entrance : entrances) {
            ImVec2 labelSize = ImGui::CalcTextSize(entrance);
            ImGui::SetCursorPosY((toolbarHeight - labelSize.y) * 0.5f);

            // Button hitbox matches just this label instead of filling the row.
            if (ImGui::InvisibleButton(entrance, labelSize)) {
                ImGui::OpenPopup(entrance);
            }

            // Draw label and hover highlight over the same small hitbox.
            ImVec2 min = ImGui::GetItemRectMin();
            ImVec2 max = ImGui::GetItemRectMax();
            ImDrawList* draw = ImGui::GetWindowDrawList();

            if (ImGui::IsItemHovered()) {
                draw->AddRectFilled(min, max, IM_COL32(80, 80, 80, 180));
            }

            draw->AddText(min, ImGui::GetColorU32(ImGuiCol_Text), entrance);

            if (ImGui::BeginPopup(entrance)) {
                for (const char* item : items) {
                    ImGui::MenuItem(item);
                }

                ImGui::EndPopup();
            }

            ImGui::SameLine();
        }
    }

    ImGui::End();
    ImGui::PopStyleVar(4);
}

void CSJEditorUI::DrawDockHost(float windowWidth, float windowHeight)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    constexpr float menuBarHeight = 18.0f;
    constexpr ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus;

    ImGui::SetNextWindowPos(viewport->WorkPos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(
        ImVec2(windowWidth, windowHeight), ImGuiCond_Always);
    ImGui::SetNextWindowViewport(viewport->ID);

    // Remove host padding so the dockspace aligns with the host bounds.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("Editor Dock Host", nullptr, hostFlags);

    ImGuiID dockspaceId = ImGui::GetID("MainDockSpace");

    if (ImGui::DockBuilderGetNode(dockspaceId) == nullptr)
    {
        ImGui::DockBuilderRemoveNode(dockspaceId);

        ImGui::DockBuilderAddNode(
            dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodePos(
            dockspaceId,
            ImVec2(viewport->WorkPos.x,
                    viewport->WorkPos.y + menuBarHeight));
        ImGui::DockBuilderSetNodeSize(
            dockspaceId,
            ImVec2(windowWidth, windowHeight - menuBarHeight));

        // First split: right-side details panel.
        ImGuiID centerId = dockspaceId;
        ImGuiID rightId = 0;
        ImGui::DockBuilderSplitNode(
            centerId, ImGuiDir_Right, 0.25f, &rightId, &centerId);

        // Split the remaining left area: bottom file panel.
        ImGuiID fileId = 0;
        ImGuiID upperId = 0;
        ImGui::DockBuilderSplitNode(
            centerId, ImGuiDir_Down, 0.30f, &fileId, &upperId);

        // Split the upper area: World Objects on the left,
        // Game Engine beside it.
        ImGuiID worldId = 0;
        ImGuiID gameId = 0;
        ImGui::DockBuilderSplitNode(
            upperId, ImGuiDir_Left, 0.30f, &worldId, &gameId);

        ImGui::DockBuilderDockWindow("World Objects", worldId);
        ImGui::DockBuilderDockWindow("Game Engine", gameId);
        ImGui::DockBuilderDockWindow("File Content", fileId);
        ImGui::DockBuilderDockWindow("Components Details", rightId);

        ImGui::DockBuilderFinish(dockspaceId);
    }

    // The menu bar occupies the top of the host; dockspace fills below.
    if (ImGui::BeginMenuBar())
    {
        if (ImGui::BeginMenu("Menu"))
        {
            ImGui::MenuItem("Reload Current Level");
            ImGui::MenuItem("Save Current Level");

            if (ImGui::BeginMenu("Debug"))
            {
                ImGui::MenuItem("Animation");
                ImGui::MenuItem("Camera");
                ImGui::MenuItem("Game Object");
                ImGui::EndMenu();
            }

            ImGui::MenuItem("Exit");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window"))
        {
            ImGui::MenuItem(
                "World Objects", nullptr, &m_worldObjectsOpen);
            ImGui::MenuItem(
                "Game Engine", nullptr, &m_gameEngineOpen);
            ImGui::MenuItem(
                "File Content", nullptr, &m_fileContentOpen);
            ImGui::MenuItem(
                "Components Details", nullptr,
                &m_componentsDetailsOpen);
            ImGui::EndMenu();
        }

        ImGui::EndMenuBar();
    }

    ImGui::DockSpace(dockspaceId);
    ImGui::End();
    ImGui::PopStyleVar();
}

void CSJEditorUI::DrawPanels() {
    if (m_worldObjectsOpen) {
        ImGui::Begin("World Objects", &m_worldObjectsOpen);
        ImGui::End();
    }

    if (m_gameEngineOpen) {
        ImGui::Begin("Game Engine", &m_gameEngineOpen, ImGuiWindowFlags_NoBackground);

        /**
         * The next code can computer the window area except toolbar, title bar and so on,
         * if use the area to render content, there will be paddings on the four direction(
         * left, top, right and bottom).
         */
        // ImVec2 panelSizeMax = ImGui::GetWindowContentRegionMax();
        // ImVec2 panelSizeMin = ImGui::GetWindowContentRegionMin();

        // ImVec2 contentMin = ImGui::GetWindowContentRegionMin();
        // ImVec2 renderPos = {panelPos.x + contentMin.x, panelPos.y + contentMin.y};
        // ImVec2 renderSize = {panelSizeMax.x - panelSizeMin.x, panelSizeMax.y - panelSizeMin.y};

        ImVec2 panelPos = ImGui::GetWindowPos();
        ImVec2 panelSize = ImGui::GetWindowSize();

        ImGuiIO& io = ImGui::GetIO();

        std::array<uint32_t, 4> viewPort = {static_cast<unsigned int>(panelPos.x * io.DisplayFramebufferScale.x),
                                            static_cast<unsigned int>(panelPos.y * io.DisplayFramebufferScale.y),
                                            static_cast<unsigned int>(panelSize.x * io.DisplayFramebufferScale.x),
                                            static_cast<unsigned int>(panelSize.y * io.DisplayFramebufferScale.y)};

        m_pUiInfo->render_system->updateViewPort(viewPort);

        ImGui::End();
    }

    if (m_fileContentOpen) {
        ImGui::Begin("File Content", &m_fileContentOpen);
        ImGui::End();
    }

    if (m_componentsDetailsOpen) {
        ImGui::Begin("Components Details", &m_componentsDetailsOpen);
        ImGui::End();
    }
}