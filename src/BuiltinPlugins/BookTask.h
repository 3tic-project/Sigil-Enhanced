#pragma once

#include <functional>

namespace BuiltinPlugins::BookTask {

// A dispatcher must finish the work before returning. The worker may access
// value snapshots and staged output only. False discards the entire stage.
using Progress = std::function<bool(int completed, int total)>;
using Work = std::function<void(const Progress &)>;
using Dispatcher = std::function<bool(const Work &)>;

inline bool run(const Dispatcher &dispatch, const Work &work)
{
    if (dispatch) return dispatch(work);
    // Non-interactive callers have no event loop or progress dialog.
    work([](int, int) { return true; });
    return true;
}

} // namespace BuiltinPlugins::BookTask
