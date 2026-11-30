// The skin instancing before the count-then-write rewrite (reference for run.sh)
// get the triangles of a mesh as a list
static uint32
meshTriangles(Mesh *mesh, bool strip, uint16 *out)
{
	uint32 n = 0;
	if(!strip){
		for(uint32 i = 0; i+2 < mesh->numIndices; i += 3){
			out[n++] = mesh->indices[i];
			out[n++] = mesh->indices[i+1];
			out[n++] = mesh->indices[i+2];
		}
		return n;
	}
	for(uint32 i = 0; i+2 < mesh->numIndices; i++){
		uint16 a = mesh->indices[i], b = mesh->indices[i+1], c = mesh->indices[i+2];
		if(a == b || b == c || a == c)
			continue;
		if(i & 1){
			out[n++] = b; out[n++] = a; out[n++] = c;
		}else{
			out[n++] = a; out[n++] = b; out[n++] = c;
		}
	}
	return n;
}

void
skinOld(Geometry *geo, InstanceDataHeader *header, bool32 reinstance)
{
	Skin *skin = Skin::get(geo);
	VertLayout l;
	makeLayout(&l, geo, 8);
	MeshHeader *meshh = geo->meshHeader;
	bool strip = meshh->flags == MeshHeader::TRISTRIP;

	if(reinstance){
		// rebuilding the batches is expensive; skinned geometry is never locked in practice
		return;
	}

	// worst case: every triangle gets its own vertices
	uint32 maxTriIdx = 0;
	Mesh *mesh = meshh->getMeshes();
	for(uint32 i = 0; i < meshh->numMeshes; i++)
		maxTriIdx += strip ? (mesh[i].numIndices > 2 ? (mesh[i].numIndices-2)*3 : 0) : mesh[i].numIndices;

	// (these may fail with the heap cut up: then the model isn't drawn yet,
	// see instMalloc; rwNewT ended the game)
	uint32 maxBatches = maxTriIdx/3 + header->numMeshes + 1;
	uint16 *tris = (uint16*)instMalloc((maxTriIdx + 3)*sizeof(uint16));
	uint16 *outIdx = (uint16*)instMalloc((maxTriIdx + 3)*sizeof(uint16));
	uint8 *outVerts = (uint8*)instMalloc((maxTriIdx + 3)*l.stride);
	int32 *remap = (int32*)instMalloc(geo->numVertices*sizeof(int32));
	SkinBatch *batches = (SkinBatch*)instMalloc(maxBatches*sizeof(SkinBatch));
	uint32 *batchIndexStart = (uint32*)instMalloc(maxBatches*sizeof(uint32));
	uint32 *batchIndexCount = (uint32*)instMalloc(maxBatches*sizeof(uint32));
	if(!tris || !outIdx || !outVerts || !remap || !batches || !batchIndexStart || !batchIndexCount){
		if(tris) rwFree(tris);
		if(outIdx) rwFree(outIdx);
		if(outVerts) rwFree(outVerts);
		if(remap) rwFree(remap);
		if(batches) rwFree(batches);
		if(batchIndexStart) rwFree(batchIndexStart);
		if(batchIndexCount) rwFree(batchIndexCount);
		header->vertexBuffer = nil;	// (instance() gives up on it)
		return;
	}

	uint32 numBatches = 0;
	uint32 numOutVerts = 0;
	uint32 numOutIdx = 0;

	uint8 prevBones[8];	// slots of the previous batch (across meshes)
	memset(prevBones, 0xFF, 8);
	InstanceData *inst = header->inst;
	for(uint32 mi = 0; mi < meshh->numMeshes; mi++, inst++){
		uint32 ntri = meshTriangles(&mesh[mi], strip, tris);
		inst->firstBatch = numBatches;
		inst->numBatches = 0;
		inst->vertexAlpha = 0;

		SkinBatch *b = nil;
		uint32 batchFirstVert = 0;
		int32 batchUsed = 0;
		for(uint32 t = 0; t < ntri; t += 3){
			// bones this triangle needs
			uint8 tb[12];
			int32 ntb = 0;
			for(int32 k = 0; k < 3; k++){
				uint8 vb[4];
				int32 nvb = vertexBones(skin, tris[t+k], vb);
				for(int32 j = 0; j < nvb; j++){
					int32 m;
					for(m = 0; m < ntb; m++)
						if(tb[m] == vb[j]) break;
					if(m == ntb) tb[ntb++] = vb[j];
				}
			}
			if(ntb > 8) ntb = 8;	// pathological, extra influences get dropped below

			// does it fit the current batch?
			// Bones keep the GE slot they had in the previous batch where
			// possible, so the renderer doesn't upload them again
			// (unused slots hold 0xFF, which the renderer skips).
			bool fits = false;
			if(b){
				int32 need = 0;
				for(int32 j = 0; j < ntb; j++){
					uint32 m;
					for(m = 0; m < 8; m++)
						if(b->bones[m] == tb[j]) break;
					if(m == 8) need++;
				}
				fits = batchUsed + need <= 8;
			}
			if(!fits){
				if(b)
					memcpy(prevBones, b->bones, 8);
				b = &batches[numBatches];
				batchIndexStart[numBatches] = numOutIdx;
				batchIndexCount[numBatches] = 0;
				numBatches++;
				inst->numBatches++;
				memset(b, 0, sizeof(SkinBatch));
				memset(b->bones, 0xFF, 8);
				batchUsed = 0;
				b->vertexOffset = numOutVerts*l.stride;
				batchFirstVert = numOutVerts;
				for(int32 v = 0; v < geo->numVertices; v++)
					remap[v] = -1;
			}
			for(int32 j = 0; j < ntb; j++){
				uint32 m;
				for(m = 0; m < 8; m++)
					if(b->bones[m] == tb[j]) break;
				if(m < 8 || batchUsed >= 8)
					continue;
				// the slot it had before, else a free slot whose old bone
				// isn't wanted here, else any free slot
				int32 slot = -1;
				for(int32 q = 0; q < 8; q++)
					if(prevBones[q] == tb[j] && b->bones[q] == 0xFF){ slot = q; break; }
				if(slot < 0)
					for(int32 q = 0; q < 8; q++)
						if(b->bones[q] == 0xFF && prevBones[q] == 0xFF){ slot = q; break; }
				if(slot < 0)
					for(int32 q = 0; q < 8; q++){
						if(b->bones[q] != 0xFF) continue;
						bool wanted = false;
						for(int32 r = 0; r < ntb; r++)
							if(prevBones[q] == tb[r]) wanted = true;
						if(!wanted){ slot = q; break; }
					}
				if(slot < 0)
					for(int32 q = 0; q < 8; q++)
						if(b->bones[q] == 0xFF){ slot = q; break; }
				b->bones[slot] = tb[j];
				batchUsed++;
				if((uint32)slot + 1 > b->numBones)
					b->numBones = slot + 1;
			}
			// emit vertices
			for(int32 k = 0; k < 3; k++){
				int32 v = tris[t+k];
				if(remap[v] < 0){
					uint8 *dst = outVerts + numOutVerts*l.stride;
					memset(dst, 0, l.stride);
					writeVertex(dst, &l, geo, v);
					// weights into batch slots, 0x80 = 1.0
					float wsum = 0.0f;
					float w8[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
					for(int32 q = 0; q < 4; q++){
						float w = skin->weights[v*4+q];
						if(w <= 0.0f) continue;
						uint8 bone = skin->indices[v*4+q];
						for(uint32 m = 0; m < b->numBones; m++)
							if(b->bones[m] == bone){
								w8[m] += w;
								wsum += w;
								break;
							}
					}
					if(wsum <= 0.0f){
						// no influence in this batch: all on the first used slot
						int32 q0 = 0;
						while(q0 < 7 && b->bones[q0] == 0xFF) q0++;
						w8[q0] = 1.0f; wsum = 1.0f;
					}
					int32 total = 0;
					for(int32 q = 0; q < 8; q++){
						int32 iw = (int32)(w8[q]/wsum*128.0f + 0.5f);
						dst[l.offWeights+q] = iw;
						total += iw;
					}
					// fix rounding so the weights add up to exactly 1
					if(total != 128){
						int32 best = 0;
						for(int32 q = 1; q < 8; q++)
							if(dst[l.offWeights+q] > dst[l.offWeights+best]) best = q;
						dst[l.offWeights+best] += 128 - total;
					}
					if(geo->flags & Geometry::PRELIT && geo->colors[v].alpha != 0xFF)
						inst->vertexAlpha = 1;
					remap[v] = numOutVerts - batchFirstVert;
					numOutVerts++;
					b->numVertices++;
				}
				outIdx[numOutIdx++] = remap[v];
				batchIndexCount[numBatches-1]++;
			}
		}
		if(b)
			memcpy(prevBones, b->bones, 8);
	}

	// final buffers
	applyLayout(header, &l);	// (skinned: never compact, weights)
	header->primType = GU_TRIANGLES;
	free16(header->indexBuffer);
	header->indexBuffer = (uint16*)instMalloc16(numOutIdx*2 + 2);
	header->vertexBuffer = header->indexBuffer ? (uint8*)instMalloc16(numOutVerts*l.stride + 16) : nil;
	header->batches = header->vertexBuffer ? (SkinBatch*)instMalloc((numBatches ? numBatches : 1)*sizeof(SkinBatch)) : nil;
	if(header->batches == nil){
		free16(header->vertexBuffer);
		header->vertexBuffer = nil;	// (instance() gives up on it)
		rwFree(tris);
		rwFree(outIdx);
		rwFree(outVerts);
		rwFree(remap);
		rwFree(batches);
		rwFree(batchIndexStart);
		rwFree(batchIndexCount);
		return;
	}
	memcpy(header->indexBuffer, outIdx, numOutIdx*2);
	memcpy(header->vertexBuffer, outVerts, numOutVerts*l.stride);
	for(uint32 i = 0; i < numBatches; i++){
		header->batches[i] = batches[i];
		// reuse numVertices of the batch as index count, vertexOffset stays
		header->batches[i].numVertices = batchIndexCount[i];
		// store the index start in the high part: keep separate array instead
	}
	header->numBatches = numBatches;
	// index start of each batch, stored after the batches
	inst = header->inst;
	for(uint32 mi = 0; mi < header->numMeshes; mi++, inst++){
		inst->indexOffset = inst->numBatches ? batchIndexStart[inst->firstBatch] : 0;
		inst->numIndex = 0;
		for(uint32 bi = 0; bi < inst->numBatches; bi++)
			inst->numIndex += batchIndexCount[inst->firstBatch+bi];
	}
	header->totalNumIndex = numOutIdx;
	header->totalNumVertex = numOutVerts;
	sceKernelDcacheWritebackRange(header->vertexBuffer, numOutVerts*l.stride);
	sceKernelDcacheWritebackRange(header->indexBuffer, numOutIdx*2);

	rwFree(tris);
	rwFree(outIdx);
	rwFree(outVerts);
	rwFree(remap);
	rwFree(batches);
	rwFree(batchIndexStart);
	rwFree(batchIndexCount);
}
