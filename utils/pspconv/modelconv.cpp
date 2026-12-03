// See modelconv.h. The file is rewritten chunk by chunk, so chunks of
// plugins this program doesn't know (the game's, Rockstar's) stay as they
// are; only the geometries change. A geometry is read with librw (to get
// exactly what the PSP would get), its GE copy made with the PSP's own
// layout code (pspmodel.h), and written as:
//   GEOMETRY
//     STRUCT     the same flags + NATIVE, counts, bounding spheres; no arrays
//     MATLIST    as it was
//     EXTENSION  the mesh list without indices, the other chunks as they
//                were (but the night colours, which the port doesn't use),
//                and NATIVEDATA with the GE copy
#include "modelconv.h"

#include <string.h>
#include <stdexcept>

#include <rw.h>
#include "src/psp/pspmodel.h"

using namespace rw;

namespace modelconv {

namespace {

typedef std::vector<uint8_t> Bytes;

enum {
	CH_STRUCT = 0x01, CH_STRING = 0x02, CH_EXTENSION = 0x03, CH_FRAMELIST = 0x0E,
	CH_GEOMETRY = 0x0F, CH_CLUMP = 0x10, CH_ATOMIC = 0x14, CH_GEOMETRYLIST = 0x1A,
	CH_MATLIST = 0x08, CH_SKIN = 0x116, CH_MESH = 0x50E, CH_NATIVEDATA = 0x510,
	CH_NIGHTCOLOURS = 0x253F2F9,	// Rockstar's extra vertex colours (night), not used by the port
};

struct Chunk {
	uint32_t type, size, libid;
	const uint8_t *data;	// contents
};

struct Bad : std::runtime_error { explicit Bad(const char *w) : std::runtime_error(w) {} };

uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
void put32(Bytes &b, uint32_t v) { uint8_t t[4]; memcpy(t, &v, 4); b.insert(b.end(), t, t+4); }
void putBytes(Bytes &b, const void *p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
void putHeader(Bytes &b, uint32_t type, uint32_t size, uint32_t libid) { put32(b, type); put32(b, size); put32(b, libid); }
void putChunk(Bytes &b, const Chunk &c) { putHeader(b, c.type, c.size, c.libid); putBytes(b, c.data, c.size); }

// the chunks inside data[0..size)
std::vector<Chunk>
children(const uint8_t *data, size_t size, bool allowTail = false)
{
	std::vector<Chunk> out;
	size_t p = 0;
	while(p + 12 <= size){
		Chunk c{ rd32(data+p), rd32(data+p+4), rd32(data+p+8), data+p+12 };
		if(c.type == 0 && c.size == 0 && allowTail)
			break;	// (the zeros after the file in gta3.img)
		if(c.size > size - p - 12)
			throw Bad("a chunk goes past the end of the file");
		out.push_back(c);
		p += 12 + c.size;
	}
	if(p != size && !allowTail)
		throw Bad("odd bytes after the chunks");
	return out;
}

uint32_t
unpackVersion(uint32_t libid)
{
	return libraryIDUnpackVersion(libid);
}

// the native data for one geometry (nil reason: made); keep: why not
const char*
makeNative(Geometry *geo, Bytes &payload)
{
	if(geo->numMorphTargets != 1) return "several morph targets";
	if(geo->numVertices <= 0 || geo->meshHeader == nil || geo->meshHeader->numMeshes == 0) return "empty";
	if(geo->morphTargets[0].vertices == nil) return "no vertices";
	if((geo->flags & Geometry::NORMALS) && geo->morphTargets[0].normals == nil) return "normals missing";
	if((geo->flags & Geometry::PRELIT) && geo->colors == nil) return "colours missing";
	if(geo->numTexCoordSets > 0 && geo->texCoords[0] == nil) return "UVs missing";
	if(geo->numVertices > 65535) return "too many vertices";
	MeshHeader *mh = geo->meshHeader;
	if(mh->totalIndices == 0) return "no triangles";

	psp::VertLayout l;
	psp::makeLayout(&l, geo, 0, true);

	psp::NativeModelHead h;
	memset(&h, 0, sizeof(h));
	h.primType = mh->flags == MeshHeader::TRISTRIP ? GU_TRIANGLE_STRIP : GU_TRIANGLES;
	h.vertexType = l.vtype | GU_INDEX_16BIT;
	h.stride = l.stride;
	h.numVertices = geo->numVertices;
	h.numIndices = mh->totalIndices;
	h.numMeshes = mh->numMeshes;
	h.offUV = (int8)l.offUV;
	h.offColor = (int8)l.offColor;
	h.offNormal = (int8)l.offNormal;
	h.offPos = (int8)l.offPos;
	h.compactPos = l.compactPos;
	h.compactUV = l.compactUV;
	h.posStep = l.posStep;
	h.posCenter[0] = l.posCenter.x;
	h.posCenter[1] = l.posCenter.y;
	h.posCenter[2] = l.posCenter.z;
	h.uvOffset[0] = l.uvOffset[0];
	h.uvOffset[1] = l.uvOffset[1];
	h.uvRange[0] = l.uvRange[0];
	h.uvRange[1] = l.uvRange[1];

	payload.clear();
	put32(payload, PLATFORM_PSP);
	put32(payload, psp::NATIVE_MODEL_VERSION);
	putBytes(payload, &h, sizeof(h));

	// meshes (as the PSP's instanceMesh and defaultInstanceCB do it)
	Mesh *mesh = mh->getMeshes();
	uint32 offset = 0, counted = 0;
	for(uint32 i = 0; i < mh->numMeshes; i++, mesh++){
		psp::NativeModelMesh m;
		int32 mat = geo->matList.findIndex(mesh->material);
		if(mat < 0) return "a mesh without its material";
		m.matIndex = mat;
		int32 nv;
		findMinVertAndNumVertices(mesh->indices, mesh->numIndices, &m.minVert, &nv);
		m.numVertices = nv;
		m.numIndices = mesh->numIndices;
		m.indexOffset = offset;
		m.vertexAlpha = 0;
		if(geo->flags & Geometry::PRELIT)
			for(int32 j = 0; j < nv; j++)
				if(geo->colors[m.minVert + j].alpha != 0xFF){
					m.vertexAlpha = 1;
					break;
				}
		for(uint32 k = 0; k < mesh->numIndices; k++)
			if(mesh->indices[k] >= (uint32)geo->numVertices) return "an index past the vertices";
		offset += mesh->numIndices;
		counted += mesh->numIndices;
		putBytes(payload, &m, sizeof(m));
	}
	if(counted != mh->totalIndices) return "index count doesn't add up";
	mesh = mh->getMeshes();
	for(uint32 i = 0; i < mh->numMeshes; i++, mesh++)
		putBytes(payload, mesh->indices, mesh->numIndices*2);
	if(payload.size() & 3)
		payload.resize(payload.size() + 2, 0);

	size_t at = payload.size();
	payload.resize(at + (size_t)geo->numVertices*l.stride, 0);
	for(int32 i = 0; i < geo->numVertices; i++)
		psp::writeVertex(&payload[at + (size_t)i*l.stride], &l, geo, i);
	if(payload.size() != psp::nativeModelSize(&h)) return "size mismatch";
	return nullptr;
}

// one GEOMETRY chunk's contents -> the new chunk (header included)
void
convertGeometry(const Chunk &g, Bytes &out, Stats &st)
{
	st.geometries++;
	std::vector<Chunk> parts = children(g.data, g.size);
	const Chunk *str = nullptr, *mat = nullptr, *ext = nullptr;
	for(auto &c : parts){
		if(c.type == CH_STRUCT && !str) str = &c;
		else if(c.type == CH_MATLIST && !mat) mat = &c;
		else if(c.type == CH_EXTENSION && !ext) ext = &c;
	}
	auto keep = [&](bool skinned) {
		if(skinned) st.skinned++; else st.otherKept++;
		putChunk(out, g);
	};
	if(str == nullptr || mat == nullptr || ext == nullptr || str->size < 16){
		keep(false);
		return;
	}
	std::vector<Chunk> exts = children(ext->data, ext->size);
	for(auto &c : exts){
		if(c.type == CH_SKIN){ keep(true); return; }
		if(c.type == CH_NATIVEDATA){ keep(false); return; }	// (converted already)
	}
	uint32_t flags = rd32(str->data);
	if(flags & Geometry::NATIVE){ keep(false); return; }

	// read it with librw, as the PSP does
	StreamMemory ms;
	ms.open((uint8*)g.data, g.size);
	Geometry *geo = Geometry::streamRead(&ms);
	ms.close();
	if(geo == nil){ keep(false); return; }
	Bytes payload;
	const char *why = makeNative(geo, payload);
	int32 numMorph = geo->numMorphTargets;
	if(why){
		geo->destroy();
		keep(false);
		return;
	}

	// STRUCT: flags + NATIVE, counts, surface properties (old files), spheres
	uint32_t version = unpackVersion(str->libid);
	size_t fixed = 16 + (version < 0x34000 ? 12 : 0);
	Bytes s;
	putBytes(s, str->data, fixed);
	uint32_t nflags = flags | Geometry::NATIVE;
	memcpy(&s[0], &nflags, 4);
	for(int32 i = 0; i < numMorph; i++){
		Sphere sp = geo->morphTargets[i].boundingSphere;
		putBytes(s, &sp, 16);
		put32(s, 0);
		put32(s, 0);
	}
	MeshHeader *mh = geo->meshHeader;

	// EXTENSION: the mesh list without indices, the rest as it was, the GE copy
	Bytes e;
	for(auto &c : exts){
		if(c.type == CH_MESH){
			Bytes m;
			put32(m, mh->flags);
			put32(m, mh->numMeshes);
			put32(m, mh->totalIndices);
			Mesh *mesh = mh->getMeshes();
			for(uint32 i = 0; i < mh->numMeshes; i++, mesh++){
				put32(m, mesh->numIndices);
				put32(m, (uint32)geo->matList.findIndex(mesh->material));
			}
			putHeader(e, CH_MESH, (uint32_t)m.size(), c.libid);
			putBytes(e, m.data(), m.size());
		}else if(c.type == CH_NIGHTCOLOURS){
			// (dropped)
		}else
			putChunk(e, c);
	}
	putHeader(e, CH_NATIVEDATA, (uint32_t)(12 + payload.size()), ext->libid);
	putHeader(e, CH_STRUCT, (uint32_t)payload.size(), ext->libid);
	putBytes(e, payload.data(), payload.size());
	geo->destroy();

	Bytes body;
	putHeader(body, CH_STRUCT, (uint32_t)s.size(), str->libid);
	putBytes(body, s.data(), s.size());
	putChunk(body, *mat);
	putHeader(body, CH_EXTENSION, (uint32_t)e.size(), ext->libid);
	putBytes(body, e.data(), e.size());
	putHeader(out, CH_GEOMETRY, (uint32_t)body.size(), g.libid);
	putBytes(out, body.data(), body.size());
	st.converted++;
	st.geometryBytesIn += 12 + g.size;
	st.geometryBytesOut += 12 + body.size();
}

void
convertClump(const Chunk &clump, Bytes &out, Stats &st)
{
	Bytes body;
	for(auto &c : children(clump.data, clump.size)){
		if(c.type != CH_GEOMETRYLIST){
			putChunk(body, c);
			continue;
		}
		Bytes list;
		for(auto &gc : children(c.data, c.size)){
			if(gc.type == CH_GEOMETRY)
				convertGeometry(gc, list, st);
			else
				putChunk(list, gc);
		}
		putHeader(body, CH_GEOMETRYLIST, (uint32_t)list.size(), c.libid);
		putBytes(body, list.data(), list.size());
	}
	putHeader(out, CH_CLUMP, (uint32_t)body.size(), clump.libid);
	putBytes(out, body.data(), body.size());
}

}

bool
convertDff(const uint8_t *data, size_t size, std::vector<uint8_t> &out, Stats &stats, std::string &error)
{
	Stats st = stats;
	try{
		std::vector<Chunk> top = children(data, size, true);
		bool any = false;
		for(auto &c : top)
			if(c.type == CH_CLUMP) any = true;
		if(!any)
			throw Bad("no clump in it");
		// (librw mustn't look for textures: the materials only need to exist)
		Texture::setLoadTextures(false);
		Texture::setCreateDummies(false);
		Bytes o;
		for(auto &c : top){
			if(c.type == CH_CLUMP)
				convertClump(c, o, st);
			else
				putChunk(o, c);
		}
		out.swap(o);
		stats = st;
		return true;
	}catch(const std::exception &e){
		error = e.what();
		return false;
	}
}

}
