#pragma once
#include <wrl.h>
#include "ResourceFunc.h"
#include "Material.h"
#include "TransformationMatrix.h"
#include "VertexData.h"
#include "ModelData.h"
#include "Transform.h"
#include "D3D12System.h"
#include "TheOrderCommand.h"
#include "PipelineStateObject.h"
#include "DirectionLight.h"
#include "TextureManager.h"
#include "WorldTransform.h"
#include "BVH.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

enum class ObjectDrawType {
	SOLID,
	WIREFRAME,
	Animation,
};

class Fngine;

class ObjectData
{
public:
	void MakeObjectData(Fngine* fngine,const std::vector<VertexData>& vertices, const std::vector<uint32_t>& indices);

	/////////////////////////
	/// 
	/// Vertex Resource
	///
	/////////////////////////
public:
	// Resourceの取得 (ComPtrの参照を返すことで、Mapや直接の操作が可能です)
	Microsoft::WRL::ComPtr<ID3D12Resource>& GetVertexResource() { return vertexResource_; }

	// BufferViewの取得
	const D3D12_VERTEX_BUFFER_VIEW& GetVertexBufferView() const { return vertexBufferView_; }

	void SetVertexBufferView(const D3D12_VERTEX_BUFFER_VIEW& view) {
		vertexBufferView_ = view;
	}

	// Dataポインタの取得
	VertexData* GetVertexData() const { return vertexData_; }

	uint32_t GetVertexCount() const { return vertexCount_; }
private:
	Microsoft::WRL::ComPtr <ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_;
	VertexData* vertexData_;
	uint32_t vertexCount_ = 0;

	/////////////////////////
	/// 
	/// Index Resource
	///
	/////////////////////////
public:
	// Resourceの取得
	Microsoft::WRL::ComPtr<ID3D12Resource>& GetIndexResource() { return indexResource_; }

	// BufferViewの取得
	const D3D12_INDEX_BUFFER_VIEW& GetIndexBufferView() const { return indexBufferView_; }

	void SetIndexBufferView(const D3D12_INDEX_BUFFER_VIEW& view) {
		indexBufferView_ = view;
	}

	// Dataポインタの取得
	uint32_t* GetIndexData() const { return indexData_; }

	// Indexの数を取得
	uint32_t GetIndexCount() const { return indexCount_; }

private:
	Microsoft::WRL::ComPtr <ID3D12Resource> indexResource_;
	D3D12_INDEX_BUFFER_VIEW indexBufferView_;
	uint32_t* indexData_;
	uint32_t indexCount_;
};