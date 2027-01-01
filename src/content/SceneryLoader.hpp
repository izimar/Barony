#pragma once

#include <set>

// Scenery indices are reserved at startup, but only the current map's models are in memory.
namespace Overhaul {
namespace SceneryLoader {
// Names the scenery model indices the new map draws and builds the missing meshes.
// Makes no OpenGL calls, so a loading thread may run it.
void use(const std::set<int>& indices);
// Releases unused buffers and uploads new ones. Call on the thread that owns OpenGL.
void upload();
// Drops a model whose mesh the engine is about to rebuild. The next upload restores it.
void forget(int index);
// Logs, once per map, a scenery model that is drawn without being in memory.
void reportMissing(int index);
}
}
