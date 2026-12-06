/************************************************************************
**
**  This file is part of Sigil-Enhanced.
**
*************************************************************************/

#pragma once

namespace SigilAgent {

class ToolRegistry;
class AgentSession;
class IBookWorkspace;
void registerInteractionTools(ToolRegistry *registry, const AgentSession *session,
                              const IBookWorkspace *workspace);

} // namespace SigilAgent
