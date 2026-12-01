#pragma once

#include "CSJRenderSystem.h"
#include "CSJWindowSystem.h"

struct CSJEditorUIInfo {
    csjruntime::CSJWindowSystem *window_system;
    csjruntime::CSJRenderSystem *render_system;
};

using CSJSpUIEditorInfoPtr = std::shared_ptr<CSJEditorUIInfo>;