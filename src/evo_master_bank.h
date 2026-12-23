#pragma once
#include <vector>

namespace EvoMasterBank {
// REAPER GetMasterTrackVisibility: bit 2 means HIDDEN in MCP.
// Project mixrowflags: bit 4 places master at right; bit 256 hides it.
inline bool visible(int nativeVisibility, int mixrowflags) {
    return nativeVisibility >= 0 ? (nativeVisibility & 2) == 0
                                 : (mixrowflags & 256) == 0;
}
template<class T> void insert(std::vector<T*>& ordered, T* master,
                              int nativeVisibility, int mixrowflags) {
    if (!master || !visible(nativeVisibility, mixrowflags)) return;
    if (mixrowflags & 4) ordered.push_back(master);
    else ordered.insert(ordered.begin(), master);
}
}
