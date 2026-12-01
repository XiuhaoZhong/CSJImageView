#pragma once

#include "CSJWindowUI/ICSJWindowUI.h"

#include "CSJEditorGlobalContext.h"

class CSJEditorUI : public csjruntime::ICSJWindowUI {
public:
    CSJEditorUI();
    ~CSJEditorUI();

    bool initialize() override;
    void renderUI() override;

    void setRenderBackend(CSJEditorUIInfo *uiInfo);

protected:
    void renderToolbar(float width);

    void DrawDockHost(float windowWidth, float windowHeight);
    void DrawPanels();

private:
    CSJSpUIEditorInfoPtr m_pUiInfo = nullptr;

    bool m_worldObjectsOpen = true;
    bool m_gameEngineOpen = true;
    bool m_fileContentOpen = true;
    bool m_componentsDetailsOpen = true;
};