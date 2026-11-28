#include "ObjectBase.h"
#include "Fngine.h"

void ObjectData::MakeObjectData(Fngine* fngine, const std::vector<VertexData>& vertices, const std::vector<uint32_t>& indices) {
	auto d3d12 = fngine->GetD3D12System();
	//   ========
	// 【 Vertex 】
	//   ========
	vertexCount_ = static_cast<uint32_t>(vertices.size());
	vertexResource_ = CreateBufferResource(d3d12.GetDevice().Get(), sizeof(VertexData) * vertices.size());
	vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));
	std::memcpy(vertexData_, vertices.data(), sizeof(VertexData) * vertices.size());

	vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = UINT(sizeof(VertexData) * vertices.size());
	vertexBufferView_.StrideInBytes = sizeof(VertexData);

	//   ========
	// 【 Vertex 】
	//   ========
	if (indices.size() > 0) {
		indexResource_ = CreateBufferResource(d3d12.GetDevice().Get(), sizeof(uint32_t) * indices.size());
		indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData_));
		std::memcpy(indexData_, indices.data(), sizeof(uint32_t) * indices.size());
		indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
		indexBufferView_.SizeInBytes = static_cast<UINT>(sizeof(uint32_t) * indices.size());
		indexBufferView_.Format = DXGI_FORMAT_R32_UINT;

		indexCount_ = static_cast<uint32_t>(indices.size());
	}
}