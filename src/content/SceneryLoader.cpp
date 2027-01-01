#include "../main.hpp"
#include "../files.hpp"
#include "../init.hpp"
#include "Scenery.hpp"
#include "SceneryLoader.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#ifdef WINDOWS
#include <malloc.h>
#endif

namespace Overhaul {
namespace SceneryLoader {
namespace {
struct Built
{
	voxel_t* voxels = nullptr;
	polymodel_t mesh{};
};

std::mutex mutex;
std::atomic<bool> pending{ false };
std::set<int> wanted;
std::set<int> loaded; // installed in models[] and polymodels[]
std::map<int, Built> staged; // built, waiting for the OpenGL thread
std::set<int> reported;

void freeVoxels(voxel_t* voxels)
{
	if ( voxels )
	{
		free(voxels->data);
		free(voxels);
	}
}

void discard(Built& built)
{
	freeVoxels(built.voxels);
	free(built.mesh.faces);
	built = {};
}

// The surface optimizer for other models compares every new quad with all earlier ones,
// which takes minutes on a landscape. Scenery only merges runs of equal cells along one axis.
void generateMesh(const voxel_t& model, polymodel_t& mesh)
{
	namespace scenery = Overhaul::Scenery;
	const int size[3] = { model.sizex, model.sizey, model.sizez };
	const int stride[3] = { model.sizey * model.sizez, model.sizez, 1 };
	constexpr real_t overlap = .03;
	std::vector<polytriangle_t> faces;
	for ( int axis = 0; axis < 3; ++axis )
	{
		const int u = (axis + 1) % 3;
		const int v = (axis + 2) % 3;
		for ( int side = 0; side < 2; ++side )
		{
			const int step = side ? stride[axis] : -stride[axis];
			for ( int a = 0; a < size[axis]; ++a )
			{
				const bool edge = a == (side ? size[axis] - 1 : 0);
				for ( int b = 0; b < size[u]; ++b )
				{
					for ( int c = 0; c < size[v]; )
					{
						const int begin = c;
						int index = a * stride[axis] + b * stride[u] + c * stride[v];
						const int color = model.data[index];
						auto exposed = [&](int cell) {
							return edge || model.data[cell + step] == scenery::empty;
						};
						++c;
						if ( color >= scenery::hidden || !exposed(index) ) { continue; }
						for ( index += stride[v]; c < size[v] && model.data[index] == color
							&& exposed(index); index += stride[v] ) { ++c; }

						vertex_t corner[4];
						for ( int i = 0; i < 4; ++i )
						{
							real_t position[3];
							position[axis] = a + side;
							// Faces of different lengths meet along an edge. A slight overlap keeps the
							// background from showing through as single pixels.
							position[u] = b + (i == 1 || i == 2 ? 1 + overlap : -overlap);
							position[v] = i >= 2 ? c + overlap : begin - overlap;
							corner[i].x = (position[0] - size[0] / 2.0) * scenery::scale;
							corner[i].y = (position[1] - size[1] / 2.0) * scenery::scale;
							corner[i].z = (position[2] - size[2] / 2.0) * scenery::scale;
						}
						real_t normal[3] = { 0.0, 0.0, 0.0 };
						normal[axis] = side ? 1.0 : -1.0;
						polytriangle_t face;
						face.normal.x = normal[0];
						face.normal.y = normal[1];
						face.normal.z = normal[2];
						face.r = model.palette[color][0];
						face.g = model.palette[color][1];
						face.b = model.palette[color][2];
						for ( int half = 0; half < 2; ++half )
						{
							// Winding follows the side that faces outward.
							const int second = half + 1;
							const int third = half + 2;
							face.vertex[0] = corner[0];
							face.vertex[1] = corner[side ? second : third];
							face.vertex[2] = corner[side ? third : second];
							faces.push_back(face);
						}
					}
				}
			}
		}
	}
	mesh.numfaces = faces.size();
	mesh.faces = nullptr;
	if ( !faces.empty() )
	{
		mesh.faces = (polytriangle_t*)malloc(sizeof(polytriangle_t) * faces.size());
		memcpy(mesh.faces, faces.data(), sizeof(polytriangle_t) * faces.size());
	}
}

// Startup checked these files, but each map reads them again and they may have changed since.
// loadVoxel trusts the sizes in the header.
bool readable(const char* name)
{
	std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> file(PHYSFS_openRead(name), PHYSFS_close);
	PHYSFS_uint32 x, y, z;
	return file && PHYSFS_readULE32(file.get(), &x) && PHYSFS_readULE32(file.get(), &y)
		&& PHYSFS_readULE32(file.get(), &z)
		&& Scenery::validFile(x, y, z, PHYSFS_fileLength(file.get()));
}

void build(int index)
{
	auto name = Scenery::path(index - Scenery::models().first).substr(5); // mounted at the game root
	Built built;
	built.voxels = readable(name.c_str()) ? loadVoxel(&name[0]) : nullptr;
	if ( !built.voxels )
	{
		printlog("[Scenery] failed to load %s", name.c_str());
		return;
	}
	generateMesh(*built.voxels, built.mesh);
	// Only the header is needed from here on. It marks the model as drawable.
	free(built.voxels->data);
	built.voxels->data = nullptr;
	staged[index] = built;
}

void deleteBuffers(polymodel_t& mesh)
{
	if ( mesh.vao ) { GL_CHECK_ERR(glDeleteVertexArrays(1, &mesh.vao)); }
	if ( mesh.positions ) { GL_CHECK_ERR(glDeleteBuffers(1, &mesh.positions)); }
	if ( mesh.colors ) { GL_CHECK_ERR(glDeleteBuffers(1, &mesh.colors)); }
	if ( mesh.normals ) { GL_CHECK_ERR(glDeleteBuffers(1, &mesh.normals)); }
	mesh.vao = mesh.positions = mesh.colors = mesh.normals = 0;
}
}

void use(const std::set<int>& indices)
{
	std::lock_guard<std::mutex> lock(mutex);
	const Uint32 start = SDL_GetTicks();
	wanted = indices;
	reported.clear();
	for ( auto it = staged.begin(); it != staged.end(); )
	{
		if ( wanted.count(it->first) ) { ++it; continue; }
		discard(it->second);
		it = staged.erase(it);
	}
	const auto changes = Scenery::changes(loaded, wanted);
	for ( const int index : changes.load )
	{
		if ( !staged.count(index) ) { build(index); }
	}
	if ( !changes.load.empty() || !changes.release.empty() )
	{
		printlog("[Scenery] map draws %d models: %d to load, %d to release, built in %u ms",
			static_cast<int>(wanted.size()), static_cast<int>(changes.load.size()),
			static_cast<int>(changes.release.size()), SDL_GetTicks() - start);
	}
	pending = true;
}

void upload()
{
	if ( !pending || !polymodels ) { return; }
	std::lock_guard<std::mutex> lock(mutex);
	pending = false;
	const Uint32 start = SDL_GetTicks();
	const auto changes = Scenery::changes(loaded, wanted);
	// Releasing first keeps the peak low.
	for ( const int index : changes.release )
	{
		deleteBuffers(polymodels[index]);
		polymodels[index].numfaces = 0;
		freeVoxels(models[index]);
		models[index] = nullptr;
		loaded.erase(index);
	}
	for ( const int index : changes.load )
	{
		if ( !staged.count(index) ) { build(index); } // forgotten since the map was read
		const auto found = staged.find(index);
		if ( found == staged.end() ) { continue; }
		deleteBuffers(polymodels[index]); // empty ones made with the other models
		freeVoxels(models[index]);
		models[index] = found->second.voxels;
		polymodels[index] = found->second.mesh;
		uploadPolyModel(polymodels[index]);
		free(polymodels[index].faces);
		polymodels[index].faces = nullptr;
		staged.erase(found);
		loaded.insert(index);
	}
	if ( !changes.load.empty() || !changes.release.empty() )
	{
#ifdef WINDOWS
		_heapmin(); // otherwise Windows keeps the meshes and voxels freed here counted against the game
#endif
		printlog("[Scenery] %d models resident, uploaded in %u ms", static_cast<int>(loaded.size()), SDL_GetTicks() - start);
	}
}

void forget(int index)
{
	std::lock_guard<std::mutex> lock(mutex);
	const auto found = staged.find(index);
	if ( found != staged.end() )
	{
		discard(found->second);
		staged.erase(found);
	}
	if ( loaded.erase(index) )
	{
		freeVoxels(models[index]);
		models[index] = nullptr;
	}
	if ( wanted.count(index) ) { pending = true; }
}

void reportMissing(int index)
{
	std::lock_guard<std::mutex> lock(mutex);
	if ( reported.insert(index).second )
	{
		printlog("[Scenery] error: model %d is drawn but not loaded", index);
	}
}
}
}
