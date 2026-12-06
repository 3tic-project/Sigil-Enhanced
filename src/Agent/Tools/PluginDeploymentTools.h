/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once

namespace SigilAgent {
class ToolRegistry;
class AgentCancellation;
class SigilBookWorkspace;
void registerPluginDeploymentTools(ToolRegistry *registry, SigilBookWorkspace *workspace = nullptr,
                                   AgentCancellation *cancellation = nullptr);
} // namespace SigilAgent
