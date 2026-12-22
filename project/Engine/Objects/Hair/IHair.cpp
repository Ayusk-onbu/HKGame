#include "IHair.h"
#include <d3dx12.h>
#include "CameraSystem.h"
#include "Chronos.h"
#include "SDFManager.h"
#include "StringPool.h"
#include "../Engine/Objects/Primitive/Box/PrimitiveBox.h"
#include "FileSystem.h"
#include "SDFFunctionManager.h"
#include <pix3.h>

// CPPのみで定義されている関数

// 各種サイズ定義（DX12の制約に合わせるアラインメント計算）
constexpr UINT AlignTo(UINT size, UINT alignment) {
	return (size + alignment - 1) & ~(alignment - 1);
}

void CreateShaderBindingTable(
	ID3D12StateObject* rtpso,
	ID3D12Device* device,
	Microsoft::WRL::ComPtr<ID3D12Resource>& sbtBuffer,
	D3D12_DISPATCH_RAYS_DESC& dispatchDesc) // 後で描画に使う設定をここに書き込む
{

	// -----------------------------------------------

		// PSOから「シェーダー識別子を取り出すためのインターフェース」をクエリする
	Microsoft::WRL::ComPtr<ID3D12StateObjectProperties> rtpsoProps;
	rtpso->QueryInterface(IID_PPV_ARGS(&rtpsoProps));

	// 各シェーダーの識別子（一辺32バイトの固有データ）を取得
	void* rayGenId = rtpsoProps->GetShaderIdentifier(L"MyRayGenShader");    // あなたのRayGen名
	void* missId = rtpsoProps->GetShaderIdentifier(L"MyMissShader");      // あなたのMiss名
	void* hairHitId = rtpsoProps->GetShaderIdentifier(L"HairHitGroup");      // さっき登録した髪のグループ名

	// -----------------------------------------------

		// GPUが分かりやすいようにメモリを分けて配置。
		// サイズの計算（32バイトアラインメントを適用）
	UINT shaderIdSize = D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES; // 常に32バイト

	UINT rayGenRecordSize = AlignTo(shaderIdSize, D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT); // 32
	UINT missRecordSize = AlignTo(shaderIdSize, D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT); // 32
	UINT hitGroupRecordSize = AlignTo(shaderIdSize, D3D12_RAYTRACING_SHADER_RECORD_BYTE_ALIGNMENT); // 32

	// 各テーブルの開始位置（オフセット）を計算（64バイトアラインメントを適用）
	UINT rayGenSectionSize = AlignTo(rayGenRecordSize, D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT);
	UINT missSectionSize = AlignTo(missRecordSize, D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT);
	UINT hitGroupSectionSize = AlignTo(hitGroupRecordSize, D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT);

	UINT totalSBTSize = rayGenSectionSize + missSectionSize + hitGroupSectionSize;

	// -----------------------------------------------

		// 3. バッファの作成（Uploadヒープで作成）
	sbtBuffer = CreateBufferResource(device, totalSBTSize);

	// 4. メモリにシェーダー識別子を書き込む
	uint8_t* pData = nullptr;
	sbtBuffer->Map(0, nullptr, reinterpret_cast<void**>(&pData));

	// 内部を一旦ゼロクリア（dataが残っている可能性をゼロにするため）
	std::memset(pData, 0, totalSBTSize);

	// 各セクションのポインタを計算
	uint8_t* pRayGenHeader = pData;
	uint8_t* pMissHeader = pRayGenHeader + rayGenSectionSize;
	uint8_t* pHitGroupHeader = pMissHeader + missSectionSize;

	// 識別子をコピー（memcpy）
	std::memcpy(pRayGenHeader, rayGenId, shaderIdSize);
	std::memcpy(pMissHeader, missId, shaderIdSize);
	std::memcpy(pHitGroupHeader, hairHitId, shaderIdSize);

	sbtBuffer->Unmap(0, nullptr);

	// -----------------------------------------------

		// 5. 【超重要】描画命令（DispatchRays）に渡すための設定（Desc）を埋める
	D3D12_GPU_VIRTUAL_ADDRESS sbtAddress = sbtBuffer->GetGPUVirtualAddress();

	// RayGenの設定(一描画につき一回しか使わないためTableでなくていい)
	dispatchDesc.RayGenerationShaderRecord.StartAddress = sbtAddress;
	dispatchDesc.RayGenerationShaderRecord.SizeInBytes = rayGenRecordSize;

	// Missの設定
	dispatchDesc.MissShaderTable.StartAddress = sbtAddress + rayGenSectionSize;
	dispatchDesc.MissShaderTable.SizeInBytes = missRecordSize;
	dispatchDesc.MissShaderTable.StrideInBytes = missRecordSize;

	// HitGroupの設定（ここに髪の毛の起動ボタンの情報が入る）
	dispatchDesc.HitGroupTable.StartAddress = sbtAddress + rayGenSectionSize + missSectionSize;
	dispatchDesc.HitGroupTable.SizeInBytes = hitGroupRecordSize;
	dispatchDesc.HitGroupTable.StrideInBytes = hitGroupRecordSize;
}

Microsoft::WRL::ComPtr<IDxcBlob> CompileRaytracingShader(
	const std::wstring& filePath,
	const wchar_t* profile, // ここには L"lib_6_5" などを渡します
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* includeHandler)
{
	Log::View(ConvertString(std::format(L"Begin DXR CompileShader, path:{}, profile:{}\n", filePath, profile)));

	IDxcBlobEncoding* shaderSource = nullptr;
	HRESULT hr = dxcUtils->LoadFile(filePath.c_str(), nullptr, &shaderSource);
	assert(SUCCEEDED(hr));

	DxcBuffer shaderSourceBuffer;
	shaderSourceBuffer.Ptr = shaderSource->GetBufferPointer();
	shaderSourceBuffer.Size = shaderSource->GetBufferSize();
	shaderSourceBuffer.Encoding = DXC_CP_UTF8;

	// 【注目！】レイトレ（ライブラリ）用のコンパイル引数
	std::vector<LPCWSTR> arguments = {
		filePath.c_str(),
		L"-T", profile,          // L"lib_6_5" などを指定
		L"-HV", L"2021",         // float32_t 等を使うためにHLSL 2021規格を有効化
		L"-Zi", L"-Qembed_debug",// デバッグ用
		L"-Od",                  // 最適化オフ（デバッグしやすくする）
		L"-Zpr",                 // 行優先（Row Major）
	};

	IDxcResult* shaderResult = nullptr;
	hr = dxcCompiler->Compile(
		&shaderSourceBuffer,
		arguments.data(),
		static_cast<UINT32>(arguments.size()),
		includeHandler,
		IID_PPV_ARGS(&shaderResult)
	);
	assert(SUCCEEDED(hr));

	// エラーチェック
	IDxcBlobUtf8* shaderError = nullptr;
	shaderResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&shaderError), nullptr);
	if (shaderError != nullptr && shaderError->GetStringLength() != 0) {
		Log::View(shaderError->GetStringPointer());
		assert(false); // 警告・エラーがあればここで止まる
	}

	// 実行用バイナリの取得
	Microsoft::WRL::ComPtr<IDxcBlob> shaderBlob = nullptr;
	hr = shaderResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
	assert(SUCCEEDED(hr));

	Log::View(ConvertString(std::format(L"DXR CompileSucceeded, path:{}\n", filePath)));

	shaderSource->Release();
	shaderResult->Release();

	return shaderBlob;
}

Microsoft::WRL::ComPtr<ID3D12StateObject> Hair::CreateHairRaytracingPSO(
	ID3D12Device5* device, // DXR対応のDevice5が必要
	ID3D12RootSignature* globalRootSignature,
	const void* shaderByteCode,
	SIZE_T shaderByteCodeSize)
{
	// -----------------------------------------------

		// お助けクラス（Descヘルパー）を初期化
	CD3DX12_STATE_OBJECT_DESC pipelineDesc(D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE);

	// -----------------------------------------------

		// DXILライブラリ（コンパイル済みシェーダー）の登録
	auto libSubobject = pipelineDesc.CreateSubobject<CD3DX12_DXIL_LIBRARY_SUBOBJECT>();
	D3D12_SHADER_BYTECODE libdxil = CD3DX12_SHADER_BYTECODE(shaderByteCode, shaderByteCodeSize);
	libSubobject->SetDXILLibrary(&libdxil);

	// 使用するシェーダー関数名をDXRに登録 -> ShaderImportで登録
	libSubobject->DefineExport(L"MyRayGenShader");
	libSubobject->DefineExport(L"MyMissShader");
	libSubobject->DefineExport(L"HairIntersectionShader");
	libSubobject->DefineExport(L"HairClosestHitShader");

	// -----------------------------------------------

		// 【最重要】ヒットグループの作成
	auto hitGroupSubobject = pipelineDesc.CreateSubobject<CD3DX12_HIT_GROUP_SUBOBJECT>();
	// 髪の毛は三角形ではないので「PROCEDURAL_PRIMITIVE」を指定します
	hitGroupSubobject->SetHitGroupType(D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE);
	// このヒットグループの名前を設定
	hitGroupSubobject->SetHitGroupExport(L"HairHitGroup");

	// 交差シェーダーとヒットシェーダーをこのグループに紐付ける
	hitGroupSubobject->SetIntersectionShaderImport(L"HairIntersectionShader");
	hitGroupSubobject->SetClosestHitShaderImport(L"HairClosestHitShader");

	// -----------------------------------------------

		// シェーダー間を行き来するデータ量の設定（データサイズの申告）
	auto shaderConfigSubobject = pipelineDesc.CreateSubobject<CD3DX12_RAYTRACING_SHADER_CONFIG_SUBOBJECT>();

	// ペイロードサイズ: RayPayload（float3 color = 12バイト）
	UINT payloadSize = sizeof(float) * 3;
	// アトリビュートサイズ: Intersectionから渡される float2 attr（8バイト）
	UINT attributeSize = sizeof(float) * 5;
	shaderConfigSubobject->Config(payloadSize, attributeSize);

	// -----------------------------------------------

		// グローバルルートシグネチャの紐付け
	auto globalRootSigSubobject = pipelineDesc.CreateSubobject<CD3DX12_GLOBAL_ROOT_SIGNATURE_SUBOBJECT>();
	globalRootSigSubobject->SetRootSignature(globalRootSignature);

	// -----------------------------------------------

		// パイプライン設定（レイの再帰の深さ）
	auto pipelineConfigSubobject = pipelineDesc.CreateSubobject<CD3DX12_RAYTRACING_PIPELINE_CONFIG_SUBOBJECT>();
	// 一次レイ（カメラからの光線）だけなら「1」でOK。鏡や影を作るなら増やします
	pipelineConfigSubobject->Config(1);

	// -----------------------------------------------

		// --- ついにビルド！ ---
	Microsoft::WRL::ComPtr<ID3D12StateObject> rtpso;
	device->CreateStateObject(pipelineDesc, IID_PPV_ARGS(&rtpso));

	return rtpso;
}

// -----------------------------------------------

void Hair::Initialize(Fngine* engine, bool isLoad, const Strands::HairSaveData& savedata) {
	//   ====================
	// 【 初期化時の共通処理 】
	//   ====================
	// ■engineの情報を取得
	engine_ = engine;
	auto commandList = engine->GetCommand().GetList().GetList();
	// ■【 RayTracingを使用するために4にキャストしたコマンドリストを取得 】
	commandList.As(&dxrCmdList_);

	// Debug時はisLoadがfalseの前提
	isStylingMode_ = !isLoad;

#ifdef USE_IMGUI
	// PIXイベントを開始
	PIXScopedEvent(commandList.Get(), PIX_COLOR_INDEX(2), "Initialize Hair Pass");
#endif// USEIMGUI

	// -------------------
	// 【 髪のマテリアル 】
	// -------------------
	HairMaterialParameter materialParameter;
	gpuHairMaterialParameterBuffer_ = std::make_unique<ConstantBuffer<HairMaterialParameter>>(engine);
	gpuHairMaterialParameterBuffer_->Initialize();

	materialParameter.shift = 0.10f;
	materialParameter.roughness = 1.0f;
	materialParameter.specular = 1.0f;
	materialParameter.scatter = 1.0f;
	materialParameter.moveDirection = { 0.0f,0.0f,0.0f };
	materialParameter.mat = characterMatrix_;

	// -------------------
	// 【 髪のSceneデータ 】
	// -------------------
	HairSceneParameter sceneParameter;
	gpuHairSceneParameterBuffer_ = std::make_unique<ConstantBuffer<HairSceneParameter>>(engine);
	gpuHairSceneParameterBuffer_->Initialize();

	sceneParameter.gravity = { 0.0f,-0.98f,-0.0f };
	sceneParameter.windDirection = { -0.0f,0.0f,0.2f };
	sceneParameter.time = 0.0f;
	sceneParameter.deltaTime = 1.0f / 60.0f;
	std::memcpy(gpuHairSceneParameterBuffer_->GetMappedData(), &sceneParameter, sizeof(HairSceneParameter));

	gpuConfigBuffer_ = std::make_unique<ConstantBuffer<Strands::HairConfig>>(engine);
	gpuConfigBuffer_->Initialize();

#pragma region 消す予定のデータ
	// ------------------------
	// 【 髪への光に関する情報 】
	// ------------------------
	//HairLightingParams lightingConfig;
	//lightingConfig.lightDirection = { 0.51f, -0.5f, 0.66f };
	//lightingConfig.lightColor = { 1.0f, 1.0f, 1.0f };
	//lightingConfig.lightIntensity = 8.0f;
	//lightingConfig.ambientColor = { 0.05f, 0.05f, 0.05f };
	//lightingConfig.hairShift = 0.10f;     // 最初は少し根元寄りにシフト
	//lightingConfig.hairExponent = 80.0f;  // 程よい細さの天使の輪
	//hairLightingParamsBuffer_ = std::make_unique<ConstantBuffer<HairLightingParams>>(engine);
	//hairLightingParamsBuffer_->Initialize();
	//std::memcpy(hairLightingParamsBuffer_->GetMappedData(), &lightingConfig, sizeof(HairLightingParams));
#pragma endregion

	// -------------------
	//
	// 【　Bufferの初期化　】
	//
	// --------------------
	guideInfoBuffer_ = std::make_unique<Structured<GuideCurve::GuideInfo>>(engine);
	strandInfoBuffer_ = std::make_unique<Structured<Strands::StrandInfo>>(engine);

	// ガイドの総本数：Load - 取得　作成 - 作成
	uint32_t totalGuides = 0;
	UINT NUM_STRANDS = 0;
	UINT totalVertices = 0;
	Strands::HairConfig hairConfig;// Loadするもの

	if (isLoad == true) {
		materialParameter.stiffness = (savedata.physicsConfig.stiffness > 0.0f) ? savedata.physicsConfig.stiffness : 50.4f;
		materialParameter.restoringForce = (savedata.physicsConfig.restoringForce > 0.0f) ? savedata.physicsConfig.restoringForce : 50.2f;
		materialParameter.damping = (savedata.physicsConfig.damping > 0.0f) ? savedata.physicsConfig.damping : 0.96f;
		materialParameter.globalSpreadRadius = (savedata.makeConfig.globalSpreadRadius > 0.0f) ? savedata.makeConfig.globalSpreadRadius : 0.05f;
		materialParameter.globalHairThickness = (savedata.makeConfig.globalHairThickness > 0.0f) ? savedata.makeConfig.globalHairThickness : 0.32f;
		std::memcpy(gpuHairMaterialParameterBuffer_->GetMappedData(), &materialParameter, sizeof(HairMaterialParameter));

		// --------------------------------
		// 【 ガイドを参照するための情報 】
		// --------------------------------
		guideInfoBuffer_->Initialize(static_cast<uint32_t>(savedata.guideInfo.size()));
		std::memcpy(guideInfoBuffer_->GetMappedData(), savedata.guideInfo.data(), sizeof(GuideCurve::GuideInfo) * savedata.guideInfo.size());

		// ------------------
		// 【 ガイドを作成 】
		// ------------------
		totalGuides = savedata.hairConfig.numGuides;
		uint32_t controllerPointCount = static_cast<uint32_t>(savedata.points.size());

		// UAVの作成
		gpuGuideBuffer_ = std::make_unique<RWStructured<GuideCurve::ControllerPoint>>(engine);
		gpuGuideBuffer_->Initialize(controllerPointCount);

		std::memcpy(gpuConfigBuffer_->GetMappedData(), &savedata.hairConfig, sizeof(Strands::HairConfig));

		uploadGuideBuffer = std::make_unique<Structured<GuideCurve::ControllerPoint>>(engine);
		uploadGuideBuffer->Initialize(controllerPointCount);
		std::memcpy(uploadGuideBuffer->GetMappedData(), savedata.points.data(), sizeof(GuideCurve::ControllerPoint) * controllerPointCount);

		strandInfoBuffer_->Initialize(static_cast<uint32_t>(savedata.strandInfos.size()));
		std::memcpy(strandInfoBuffer_->GetMappedData(), savedata.strandInfos.data(), sizeof(Strands::StrandInfo) * savedata.strandInfos.size());

		NUM_STRANDS = static_cast<UINT>(savedata.hairConfig.numStrands);
		gpuChildStrandBuffer_ = std::make_unique<Structured<Strands::ChildStrand>>(engine);
		gpuChildStrandBuffer_->Initialize(static_cast<UINT>(savedata.childStrands.size()));
		std::memcpy(gpuChildStrandBuffer_->GetMappedData(), savedata.childStrands.data(), sizeof(Strands::ChildStrand) * savedata.childStrands.size());
		Log::View("Child strands loaded from save data.");

		for (const auto& info : savedata.strandInfos) {
			totalVertices += static_cast<UINT>(info.vertexCount);
		}
	}	
	else {
		// --- 髪のMaterial ---
		materialParameter.stiffness = 50.4f;
		materialParameter.restoringForce = 50.2f;
		materialParameter.damping = 0.96f;
		materialParameter.globalSpreadRadius = 0.05f;
		materialParameter.globalHairThickness = 0.32f;
		std::memcpy(gpuHairMaterialParameterBuffer_->GetMappedData(), &materialParameter, sizeof(HairMaterialParameter));

		// 最大数
		hairConfig.numGuides = 1000;       // ガイドの総本数
		hairConfig.pointPerGuide = 64;      // ガイド一本を作る最大数
		hairConfig.pointPerStrand = 128;     // ストランド一本を作る数
		hairConfig.numStrands = 50000.0f;     // ストランドの総本数
		std::memcpy(gpuConfigBuffer_->GetMappedData(), &hairConfig, sizeof(Strands::HairConfig));

		totalGuides = hairConfig.numGuides;
		// ガイドを構成する頂点数の合計 = ガイドの本数 x ガイドを構成する頂点数
		UINT controllerPointSum = static_cast<UINT>(hairConfig.numGuides * hairConfig.pointPerGuide);

		guideInfoBuffer_->Initialize(hairConfig.numGuides);

		// UAVの作成：ガイドを管理するためのBuffer
		gpuGuideBuffer_ = std::make_unique<RWStructured<GuideCurve::ControllerPoint>>(engine);
		gpuGuideBuffer_->Initialize(controllerPointSum);

		// dataをコピーするためだけに作成
		uploadGuideBuffer = std::make_unique<Structured<GuideCurve::ControllerPoint>>(engine);
		uploadGuideBuffer->Initialize(controllerPointSum);

		strandInfoBuffer_->Initialize(static_cast<uint32_t>(hairConfig.numStrands * hairConfig.pointPerStrand));

		float spreadRadius = 0.005f;
		NUM_STRANDS = static_cast<UINT>(gpuConfigBuffer_->GetMappedData()->numStrands);
		std::vector<Strands::ChildStrand> childStrands;
		auto rand = RandomUtils::GetInstance();

		//   ================
		// 【 ストランド設計 】
		//   ================
		for (UINT s = 0; s < NUM_STRANDS; ++s) {
			Strands::ChildStrand child;

			uint32_t targetGuideId = rand->GetHighRandom().GetInt(0, gpuConfigBuffer_->GetMappedData()->numGuides - 1); // ランダムに1本選ぶ
			child.parentGuideIds[0] = targetGuideId;
			child.parentGuideIds[1] = targetGuideId;
			child.parentGuideIds[2] = targetGuideId;
			child.blendMode = 0; // 単一ガイド追従モード//

			child.weights[0] = 1.0f;
			child.weights[1] = 0.0f;
			child.weights[2] = 0.0f;

			child.twistAngle = Deg2Rad(1080.0f); // 3回転ドリルねじれ
			child.clumpForce = 0.8f;             // ギュッと束ねる

			//child.lengthScale = 0.9f + rand->GetHighRandom().GetFloat(0.0f, 0.2f);
			child.lengthScale = 1.0f;

			// ガイドの周りに散らすオフセット
			float angle = static_cast<float>(rand->GetHighRandom().GetInt(0, 360));
			float r = sqrtf(rand->GetHighRandom().GetFloat(0.0f, 1.0f)) * spreadRadius;
			child.offset = Vector2(std::cosf(Deg2Rad(angle)) * r, std::sinf(Deg2Rad(angle)) * r);

			child.seed = s; // チラつき防止固定シード
			child.waveAmplitude = 0.01f;
			child.waveFrequency = 4.0f;
			child.noise = 0.0f;

			childStrands.push_back(child);
		}

		gpuChildStrandBuffer_ = std::make_unique<Structured<Strands::ChildStrand>>(engine);
		gpuChildStrandBuffer_->Initialize(static_cast<UINT>(childStrands.size()));
		std::memcpy(gpuChildStrandBuffer_->GetMappedData(), childStrands.data(), sizeof(Strands::ChildStrand) * childStrands.size());

		Log::View("Child strands generated.\n");
		totalVertices = NUM_STRANDS * gpuConfigBuffer_->GetMappedData()->pointPerStrand;

		// もし、クラッシュしたりデータがゴミだった場合は、偽のデータを作成してとりあえず詰めてください
		Log::View("if you Clash when make only buffer ni Please nise data");
	}

	// 初期位置データを uploadGuideBuffer から gpuGuideBuffer_ へコピー
	auto transitionToCopyDest = CD3DX12_RESOURCE_BARRIER::Transition(
		gpuGuideBuffer_->GetResource(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST);
	dxrCmdList_->ResourceBarrier(1, &transitionToCopyDest);

	dxrCmdList_->CopyResource(gpuGuideBuffer_->GetResource(), uploadGuideBuffer->GetResource());

	auto transitionToSRV = CD3DX12_RESOURCE_BARRIER::Transition(
		gpuGuideBuffer_->GetResource(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	dxrCmdList_->ResourceBarrier(1, &transitionToSRV);

	// ==========================================
	// 【 生成結果・AABB用バッファのメモリ確保 】
	// ==========================================
	hairVertexBuffer_ = std::make_unique<RWStructured<Strands::StrandVertex>>(engine);
	hairVertexBuffer_->Initialize(totalVertices);
	hairVertexBuffer_->GetResource()->SetName(L"HairVertexBuffer");

	//  ================================
	//  【　AABBBufferについての処理　】
	//  ================================
	std::vector<Strands::SegmentData> cpuSegments;
	if (isLoad == true) {
		cpuSegments = savedata.segments;
	}
	else {
		for (int i = 0; i < hairConfig.numStrands; ++i) {
			// 各髪の毛(ストランド)のセグメントを生成
			for (uint32_t j = 0; j < hairConfig.pointPerStrand - 1; ++j) {
				Strands::SegmentData seg;
				seg.v0_Index = i * hairConfig.pointPerStrand + j;
				seg.v1_Index = i * hairConfig.pointPerStrand + j + 1;
				cpuSegments.push_back(seg);
			}
		}
	}

	segmentBuffer_ = std::make_unique<Structured<Strands::SegmentData>>(engine);
	segmentBuffer_->Initialize(static_cast<uint32_t>(cpuSegments.size()));
	segmentBuffer_->GetResource()->SetName(L"HairSegmentBuffer");
	std::memcpy(segmentBuffer_->GetMappedData(), cpuSegments.data(), sizeof(Strands::SegmentData) * cpuSegments.size());

	hairFlatVertexBuffer_ = std::make_unique<RWStructured<Strands::StrandVertex>>(engine);
	hairFlatVertexBuffer_->Initialize(static_cast<uint32_t>(cpuSegments.size()) * 2);
	hairFlatVertexBuffer_->GetResource()->SetName(L"HairFlatVertexBuffer");

	hairAABBBuffer_ = std::make_unique<RWStructured<D3D12_RAYTRACING_AABB>>(engine);
	hairAABBBuffer_->Initialize(static_cast<uint32_t>(cpuSegments.size()));
	hairAABBBuffer_->GetResource()->SetName(L"HairAABBBuffer");

	D3D12_RESOURCE_BARRIER initializeHairBuffers[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(hairVertexBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(hairAABBBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(hairFlatVertexBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
	};
	dxrCmdList_->ResourceBarrier(_countof(initializeHairBuffers), initializeHairBuffers);

	Log::View("AABB Compleate\n");

	// =============================
	// 【 DXR用の加速構造体の作成 】
	// =============================
	auto pDevice = engine->GetD3D12System().GetDevice().Get();
	Microsoft::WRL::ComPtr <ID3D12Device5> pDevice5 = nullptr;
	HRESULT hr = pDevice->QueryInterface(IID_PPV_ARGS(&pDevice5));

	isGpuUpdateRequested_ = true;
}
//////////////////////////////
//   ====================
// 【      更新処理      】
//   ====================
//////////////////////////////
void Hair::Update(float deltaTime, const Matrix4x4& mat) {

	auto chronos = Chronos::GetInstance();
	characterMatrix_ = mat;

	// ===========================
	// 【 GPUへパラメータを統合 】
	// ===========================
	gpuHairMaterialParameterBuffer_->GetMappedData()->mat = Matrix4x4::Transpose(characterMatrix_);

	// 1/30秒（約0.033秒）以上に deltaTime が跳ね上がらないように制限する
	float safeDeltaTime = std::min(chronos->GetGameDeltaTime(), 1.0f / 30.0f);
	gpuHairSceneParameterBuffer_->GetMappedData()->deltaTime = safeDeltaTime;
	gpuHairSceneParameterBuffer_->GetMappedData()->time = chronos->GetGameTime();

	// mat から現在の位置を抽出
	Vector3 currentPos = { mat.m[3][0], mat.m[3][1], mat.m[3][2] };

	if (!isFirstFrame_) {
		// ワールド空間での移動量（今回 - 前回）
		//Vector3 worldMove = currentPos - prevPosition_;
		//gpuHairMaterialParameterBuffer_->GetMappedData()->moveDirection = worldMove;
		// 生の移動量を計算
		Vector3 rawWorldMove = currentPos - prevPosition_;

		// 慣性スケール（Inertia Scale）の適用（0.1f 〜 0.2f 程度に抑える）
		float inertiaScale = 0.15f;
		Vector3 scaledMove = rawWorldMove * inertiaScale;

		// 移動量の激しい変化（スパイク）をなめらかにする（ローパスフィルター）
		static Vector3 smoothedMove = { 0.0f, 0.0f, 0.0f };
		float smoothingFactor = 0.2f; // 小さいほどなめらか
		smoothedMove.x = smoothedMove.x + (scaledMove.x - smoothedMove.x) * smoothingFactor;
		smoothedMove.y = smoothedMove.y + (scaledMove.y - smoothedMove.y) * smoothingFactor;
		smoothedMove.z = smoothedMove.z + (scaledMove.z - smoothedMove.z) * smoothingFactor;

		// 1フレームあたりの最大移動影響量にキャップ（上限）をかける
		float maxMoveLen = 0.05f; // 秒速ではなく1フレームあたりの限界値
		float moveLen = std::sqrt(smoothedMove.x * smoothedMove.x + smoothedMove.y * smoothedMove.y + smoothedMove.z * smoothedMove.z);
		if (moveLen > maxMoveLen) {
			smoothedMove = (smoothedMove / moveLen) * maxMoveLen;
		}

		// 補正後の移動量をGPUへ渡す
		gpuHairMaterialParameterBuffer_->GetMappedData()->moveDirection = rawWorldMove;
	}
	else {
		// 座標変換
		if (uploadGuideBuffer) {
			auto* points = uploadGuideBuffer->GetMappedData();
			uint32_t count = uploadGuideBuffer->GetNumElements();
			for (uint32_t i = 0; i < count; ++i) {
				// homePosition(ローカル) を ワールド座標 に初回変換
				points[i].position = Matrix4x4::Transform(points[i].homePosition, mat);
				points[i].velocity = Vector3(0.0f, 0.0f, 0.0f);
			}
			RequestNotifyUpdate(); // GPUへの転送をリクエスト
		}
		isFirstFrame_ = false;
	}
	prevPosition_ = currentPos;

	ID3D12DescriptorHeap* ppHeaps[] = { SRVManager::GetInstance()->GetHeap() };
	// コマンドリストにヒープをセット（テーブルをセットするより【前】に呼ぶ！）
	dxrCmdList_->SetDescriptorHeaps(_countof(ppHeaps), ppHeaps);

#ifdef USE_IMGUI
	// PIXイベントを開始
	PIXScopedEvent(dxrCmdList_.Get(), PIX_COLOR_INDEX(2), "Update Hair Pass");
#endif// USEIMGUI

	bool isRebuildBLAS = isGpuUpdateRequested_;

	// おそらくisGpuUpdateRequested_がTrueになるとPhysicsCSが動かなくなるバグがある。
	if (isGpuUpdateRequested_) {
		// コピー先に遷移
		auto transitionToCopyDest = CD3DX12_RESOURCE_BARRIER::Transition(
			gpuGuideBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
			D3D12_RESOURCE_STATE_COPY_DEST);

		// バリア開始
		D3D12_RESOURCE_BARRIER barriers[] = { transitionToCopyDest };
		dxrCmdList_->ResourceBarrier(1, barriers);

		// コピー開始
		dxrCmdList_->CopyResource(gpuGuideBuffer_->GetResource(), uploadGuideBuffer->GetResource());

		// コピーが終わったら、UAVバッファを「UAVとして使える状態」に戻す
		auto transitionToUAV = CD3DX12_RESOURCE_BARRIER::Transition(
			gpuGuideBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_COPY_DEST,
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
		dxrCmdList_->ResourceBarrier(1, &transitionToUAV);

		isGpuUpdateRequested_ = false;
	}

	//   ====================
	// 【 Compute Shader の リソースバリア処理 】
	//   ====================
	D3D12_RESOURCE_BARRIER preCSBarriers[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(gpuGuideBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
		CD3DX12_RESOURCE_BARRIER::Transition(hairVertexBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
		CD3DX12_RESOURCE_BARRIER::Transition(hairAABBBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
		CD3DX12_RESOURCE_BARRIER::Transition(hairFlatVertexBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
	};
	dxrCmdList_->ResourceBarrier(_countof(preCSBarriers), preCSBarriers);

	//   =====================
	// 【 HairGuideの物理演算 】
	//   =====================
	uint32_t totalGuides = gpuConfigBuffer_->GetMappedData()->numGuides;
	uint32_t physicsGroupX = (totalGuides + 63) / 64;

	if (isStylingMode_) {
		// スタイリング画面専用：物理なし（homePosition * characterMatrix_ の基準姿勢をそのまま出力）
		dxrCmdList_->SetComputeRootSignature(PSOManager::GetInstance()->GetPSO("HairStylingCS").GetRootSignature().GetRS().Get());
		dxrCmdList_->SetPipelineState(PSOManager::GetInstance()->GetPSO("HairStylingCS").GetCPS().Get());

		dxrCmdList_->SetComputeRootConstantBufferView(0, gpuHairMaterialParameterBuffer_->GetGPUVirtualAddress());
		dxrCmdList_->SetComputeRootConstantBufferView(1, gpuConfigBuffer_->GetGPUVirtualAddress());
		dxrCmdList_->SetComputeRootDescriptorTable(2, guideInfoBuffer_->GetSRVHandleGPU());
		dxrCmdList_->SetComputeRootDescriptorTable(3, gpuGuideBuffer_->GetUAVHandleGPU());

		dxrCmdList_->Dispatch(physicsGroupX, 1, 1);
	}
	else {
		// インゲーム本番：XPBD ＋ SDF衝突 物理演算CS
		dxrCmdList_->SetComputeRootSignature(PSOManager::GetInstance()->GetPSO("HairPhysicsCS").GetRootSignature().GetRS().Get());
		dxrCmdList_->SetPipelineState(PSOManager::GetInstance()->GetPSO("HairPhysicsCS").GetCPS().Get());

		dxrCmdList_->SetComputeRootConstantBufferView(0, gpuHairMaterialParameterBuffer_->GetGPUVirtualAddress());
		dxrCmdList_->SetComputeRootConstantBufferView(1, gpuHairSceneParameterBuffer_->GetGPUVirtualAddress());
		dxrCmdList_->SetComputeRootConstantBufferView(2, gpuConfigBuffer_->GetGPUVirtualAddress());
		dxrCmdList_->SetComputeRoot32BitConstant(3, SDFFunctionManager::GetInstance()->GetActiveInstanceCount(), 0);
		dxrCmdList_->SetComputeRootDescriptorTable(4, guideInfoBuffer_->GetSRVHandleGPU());
		dxrCmdList_->SetComputeRootDescriptorTable(5, SDFFunctionManager::GetInstance()->GetInstanceBufferSRVHandleGPU());
		dxrCmdList_->SetComputeRootDescriptorTable(6, SDFFunctionManager::GetInstance()->GetNodeBufferSRVHandleGPU());
		dxrCmdList_->SetComputeRootDescriptorTable(7, gpuGuideBuffer_->GetUAVHandleGPU());

		dxrCmdList_->Dispatch(physicsGroupX, 1, 1);
	}

	auto barrierGuide = CD3DX12_RESOURCE_BARRIER::Transition(
		gpuGuideBuffer_->GetResource(),
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
		D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	dxrCmdList_->ResourceBarrier(1, &barrierGuide);

	//   =====================
	// 【 Strands作成の再計算 】
	//   =====================
	uint32_t totalStrands = gpuChildStrandBuffer_->GetNumElements();
	uint32_t generateGroupX = (totalStrands + 63) / 64;

	dxrCmdList_->SetComputeRootSignature(PSOManager::GetInstance()->GetPSO("HairGenerateCS").GetRootSignature().GetRS().Get());
	dxrCmdList_->SetPipelineState(PSOManager::GetInstance()->GetPSO("HairGenerateCS").GetCPS().Get());

	dxrCmdList_->SetComputeRootDescriptorTable(0, gpuGuideBuffer_->GetSRVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(1, gpuChildStrandBuffer_->GetSRVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(2, strandInfoBuffer_->GetSRVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(3, guideInfoBuffer_->GetSRVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(4, hairVertexBuffer_->GetUAVHandleGPU());
	dxrCmdList_->SetComputeRootConstantBufferView(5, gpuHairMaterialParameterBuffer_->GetGPUVirtualAddress());
	dxrCmdList_->SetComputeRootConstantBufferView(6, gpuConfigBuffer_->GetGPUVirtualAddress());

	dxrCmdList_->Dispatch(generateGroupX, 1, 1);

	auto barrierVertices = CD3DX12_RESOURCE_BARRIER::Transition(
		hairVertexBuffer_->GetResource(),
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
		D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
	dxrCmdList_->ResourceBarrier(1, &barrierVertices);

	//   ==================
	// 【 AABB作成の再計算 】
	//   ==================
	dxrCmdList_->SetComputeRootSignature(PSOManager::GetInstance()->GetPSO("HairAABBCS").GetRootSignature().GetRS().Get());
	dxrCmdList_->SetPipelineState(PSOManager::GetInstance()->GetPSO("HairAABBCS").GetCPS().Get());
	// ここにRootSignatureのやつを設定していく
	dxrCmdList_->SetComputeRootConstantBufferView(0, gpuConfigBuffer_->GetGPUVirtualAddress());
	dxrCmdList_->SetComputeRootDescriptorTable(1, hairVertexBuffer_->GetSRVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(2, strandInfoBuffer_->GetSRVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(3, hairAABBBuffer_->GetUAVHandleGPU());
	dxrCmdList_->SetComputeRootDescriptorTable(4, hairFlatVertexBuffer_->GetUAVHandleGPU());

	dxrCmdList_->Dispatch(generateGroupX, 1, 1);

	D3D12_RESOURCE_BARRIER postAABBBarriers[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(hairAABBBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
		CD3DX12_RESOURCE_BARRIER::Transition(hairFlatVertexBuffer_->GetResource(),
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
	};
	dxrCmdList_->ResourceBarrier(_countof(postAABBBarriers), postAABBBarriers);

	// -----------------------------------------------
#ifdef USE_IMGUI
	ImGui::Begin("Hair");
	ImGui::DragFloat3("gravity", &gpuHairSceneParameterBuffer_->GetMappedData()->gravity.x, 0.01f, -1.0f, 1.0f);
	ImGui::DragFloat3("Wind Direction ", &gpuHairSceneParameterBuffer_->GetMappedData()->windDirection.x, 0.01f, -1.0f, 1.0f);
	ImGui::DragFloat("globalHairThickness ", &gpuHairMaterialParameterBuffer_->GetMappedData()->globalHairThickness, 0.0001f, 0.0f, 1.0f);
	ImGui::DragFloat("globalSpreadRadius ", &gpuHairMaterialParameterBuffer_->GetMappedData()->globalSpreadRadius, 0.0001f, 0.0f, 1.0f);
	ImGui::DragFloat("stiffness：剛性 ", &gpuHairMaterialParameterBuffer_->GetMappedData()->stiffness, 0.0001f, 0.0f, 1.0f);
	ImGui::DragFloat("restoringForce：復元力", &gpuHairMaterialParameterBuffer_->GetMappedData()->restoringForce, 0.0001f, 0.0f, 1.0f);
	ImGui::DragFloat("damping：減衰力", &gpuHairMaterialParameterBuffer_->GetMappedData()->damping, 0.0001f, 0.0f, 1.0f);

	// --- ライティング・見た目の設定 ---
	ImGui::Separator(); // 境界線
	ImGui::Text("【 ライティング ＆ ツヤ（天使の輪）設定 】");
	// ライト方向
	//ImGui::DragFloat3("ライトの照射方向", &hairLightingParamsBuffer_->GetMappedData()->lightDirection.x, 0.01f, -1.0f, 1.0f);
	// ライトカラー
	//ImGui::ColorEdit3("ライトの色", &hairLightingParamsBuffer_->GetMappedData()->lightColor.x);
	// ライト強度
	//ImGui::DragFloat("ライトの明るさ", &hairLightingParamsBuffer_->GetMappedData()->lightIntensity, 0.05f, 0.0f, 10.0f);
	// 環境光
	//ImGui::ColorEdit3("暗部の明るさ (環境光)", &hairLightingParamsBuffer_->GetMappedData()->ambientColor.x);
	// 天使の輪のズレ（シフト）
	// 左右にスライドすると、天使の輪が毛先側・根元側にリアルタイムで上下移動します
	ImGui::DragFloat("天使の輪の位置 (シフト)", &gpuHairMaterialParameterBuffer_->GetMappedData()->shift, 0.005f, -0.5f, 0.5f);
	// 天使の輪のシャープさ
	// 小さいとボヤッと全体が光り、大きくするとキュッと細い綺麗な輪になります
	//ImGui::DragFloat("天使の輪の鋭さ (ツヤ)", &hairLightingParamsBuffer_->GetMappedData()->hairExponent, 0.5f, 1.0f, 500.0f);
	ImGui::End();
#endif// USE_IMGUI
}

bool Hair::SaveToFile(const std::string& filename) {
	auto* hairConfig = GetCPUGuideConfig();
	if (!hairConfig || !guideInfoBuffer_ || !strandInfoBuffer_) return false;

	Strands::HairSaveData saveData{};

	// コンフィグ類のコピー
	saveData.hairConfig = *hairConfig;

	// --- データ収集ロジック ---
	uint32_t activeGuides = 0;
	uint32_t activeGuidePoints = 0;
	for (uint32_t i = 0; i < guideInfoBuffer_->GetNumElements(); ++i) {
		uint32_t vCount = guideInfoBuffer_->GetMappedData()[i].vertexCount;
		if (vCount == 0) {
			break;
		}
		++activeGuides;
		activeGuidePoints += vCount;
	}

	if (activeGuides > 0) {
		auto* data = GetCPUGuideInfoData();
		saveData.guideInfo.assign(data, data + activeGuides);
	}
	if (activeGuidePoints > 0) {
		auto* data = GetCPUGuideData();
		saveData.points.assign(data, data + activeGuidePoints);
	}

	saveData.hairConfig.numGuides = activeGuides;

	uint32_t activeStrands = 0;
	for (uint32_t i = 0; i < strandInfoBuffer_->GetNumElements(); ++i) {
		if (strandInfoBuffer_->GetMappedData()[i].vertexCount > 0) { ++activeStrands; }
	}
	if (activeStrands > 0) {
		auto* infoData = GetCPUStrandInfoData();
		auto* childData = GetCPUChildStrandData();
		saveData.strandInfos.assign(infoData, infoData + activeStrands);
		saveData.childStrands.assign(childData, childData + activeStrands);
	}

	saveData.hairConfig.numStrands = static_cast<float>(activeStrands);

	uint32_t totalSegments = 0;
	for (const auto& info : saveData.strandInfos) {
		if (info.vertexCount > 1) { totalSegments += (info.vertexCount - 1); }
	}
	if (totalSegments > 0) {
		auto* data = GetCPUSegmentData();
		saveData.segments.assign(data, data + totalSegments);
	}

	// --- JSON への保存 ---
	// FileSystemのテンプレートがよしなにJSON化してファイルに保存してくれます
	return FileSystem::SaveToFile(filename, saveData);
}

bool Hair::LoadFromFile(const std::string& filename) {
	Strands::HairSaveData loadedData{};

	// --- JSON からの読み込み ---
	// FileSystemがJSONを読み込み、構造体とvector配列に全て復元してくれます
	if (!FileSystem::LoadFromFile(filename, loadedData)) {
		std::cerr << "[Hair::Load] Failed to load JSON file: " << filename << std::endl;
		return false;
	}

	// --- マッピングメモリへの数値を直接上書き（再登録） ---
	if (gpuConfigBuffer_) {
		*gpuConfigBuffer_->GetMappedData() = loadedData.hairConfig;
	}

	// 各バッファにmemcpyで流し込む（すでに確保されている最大サイズを超えないように std::min で制限！）
	if (uploadGuideBuffer && !loadedData.points.empty()) {

		for (auto& point : loadedData.points) {
			point.position = Matrix4x4::Transform(point.homePosition, characterMatrix_);
			point.velocity = { 0.0f,0.0f,0.0f };
		}

		size_t copyCount = (std::min)((size_t)uploadGuideBuffer->GetNumElements(), loadedData.points.size());
		std::memcpy(uploadGuideBuffer->GetMappedData(), loadedData.points.data(), copyCount * sizeof(GuideCurve::ControllerPoint));
	}
	if (guideInfoBuffer_ && !loadedData.guideInfo.empty()) {
		size_t copyCount = (std::min)((size_t)guideInfoBuffer_->GetNumElements(), loadedData.guideInfo.size());
		std::memcpy(guideInfoBuffer_->GetMappedData(), loadedData.guideInfo.data(), copyCount * sizeof(GuideCurve::GuideInfo));
	}
	if (gpuChildStrandBuffer_ && !loadedData.childStrands.empty()) {
		size_t copyCount = (std::min)((size_t)gpuChildStrandBuffer_->GetNumElements(), loadedData.childStrands.size());
		std::memcpy(gpuChildStrandBuffer_->GetMappedData(), loadedData.childStrands.data(), copyCount * sizeof(Strands::ChildStrand));
	}
	if (strandInfoBuffer_ && !loadedData.strandInfos.empty()) {
		size_t copyCount = (std::min)((size_t)strandInfoBuffer_->GetNumElements(), loadedData.strandInfos.size());
		std::memcpy(strandInfoBuffer_->GetMappedData(), loadedData.strandInfos.data(), copyCount * sizeof(Strands::StrandInfo));
	}
	if (segmentBuffer_ && !loadedData.segments.empty()) {
		size_t copyCount = (std::min)((size_t)segmentBuffer_->GetNumElements(), loadedData.segments.size());
		std::memcpy(segmentBuffer_->GetMappedData(), loadedData.segments.data(), copyCount * sizeof(Strands::SegmentData));
	}

	// メモリの書き換えが終わったので、GPUへの同期をリクエスト
	RequestNotifyUpdate();
	MarkGuideTopologyDirty();

	return true;
}

bool Hair::AddVertexToGuide(uint32_t guideIndex, const GuideCurve::ControllerPoint* customPoint) {
	if (!uploadGuideBuffer || !guideInfoBuffer_) return false;
	uint32_t totalGuideCount = GetCPUGuideInfoCount();
	if (guideIndex >= totalGuideCount) return false;

	// ガイドの情報取得
	auto* guideInfos = GetCPUGuideInfoData();
	// 頂点data
	auto* points = GetCPUGuideData();

	// 現在使用中の全頂点数と上限チェック
	uint32_t totalActivePoints = GetCPUActiveGuideCount();
	if (totalActivePoints >= uploadGuideBuffer->GetNumElements()) {
		return false; // 容量上限
	}

	// 追加するガイドの情報を取得
	GuideCurve::GuideInfo& targetGuide = guideInfos[guideIndex];
	// 追加する頂点の挿入位置を計算
	uint32_t insertIndex = targetGuide.vertexStartIndex + targetGuide.vertexCount;

	// 挿入位置以降の頂点データを1つ後ろへシフト
	for (uint32_t i = totalActivePoints; i > insertIndex; --i) {
		points[i] = points[i - 1];
	}

	// 追加する頂点データの作成
	GuideCurve::ControllerPoint newPoint{};
	// customPointが指定されていればそれをコピー、そうでなければ末尾の制御点から延伸方向を計算して補間セット
	if (customPoint) {
		newPoint = *customPoint;
	}
	else {
		// 末尾の制御点から延伸方向を計算して補間セット
		if (targetGuide.vertexCount > 0) {
			uint32_t lastIdx = insertIndex - 1;
			const auto& lastPoint = points[lastIdx];
			Vector3 dir = { 0.0f, -lastPoint.nextToLength, 0.0f };

			if (targetGuide.vertexCount > 1) {
				Vector3 prevPos = points[lastIdx - 1].position;
				Vector3 diff = { lastPoint.position.x - prevPos.x, lastPoint.position.y - prevPos.y, lastPoint.position.z - prevPos.z };
				float len = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
				if (len > 0.0001f) {
					dir = { (diff.x / len) * lastPoint.nextToLength, (diff.y / len) * lastPoint.nextToLength, (diff.z / len) * lastPoint.nextToLength };
				}
			}

			newPoint.position = { lastPoint.position.x + dir.x, lastPoint.position.y + dir.y, lastPoint.position.z + dir.z };
			newPoint.homePosition = newPoint.position;
			newPoint.radius = lastPoint.radius * 0.9f;
			newPoint.color = lastPoint.color;
			newPoint.nextToLength = lastPoint.nextToLength;
			newPoint.physicsWeight = (std::min)(1.0f, lastPoint.physicsWeight + 0.1f);
		}
	}

	// 頂点dataを挿入
	points[insertIndex] = newPoint;

	// 対象ガイドの頂点数を加算
	targetGuide.vertexCount++;

	// 後続ガイドの開始オフセットを+1更新
	for (uint32_t g = guideIndex + 1; g < totalGuideCount; ++g) {
		if (guideInfos[g].vertexCount > 0) {
			guideInfos[g].vertexStartIndex++;
		}
	}

	// GPU更新通知
	RequestNotifyUpdate();
	MarkGuideTopologyDirty();
	return true;
}

bool Hair::RemoveVertexFromGuide(uint32_t guideIndex, int pointIndexWithinGuide) {
	if (!uploadGuideBuffer || !guideInfoBuffer_) return false;
	uint32_t totalGuideCount = GetCPUGuideInfoCount();
	if (guideIndex >= totalGuideCount) return false;

	// ガイド情報の取得
	auto* guideInfos = GetCPUGuideInfoData();
	// 頂点dataを取得
	auto* points = GetCPUGuideData();
	GuideCurve::GuideInfo& targetGuide = guideInfos[guideIndex];

	// ガイドの形状維持のため最小2個の頂点は残す
	if (targetGuide.vertexCount <= 2) return false;

	// 削除対象の指定 (-1なら末尾)
	uint32_t removeOffset = (pointIndexWithinGuide < 0 || pointIndexWithinGuide >= static_cast<int>(targetGuide.vertexCount))
		? (targetGuide.vertexCount - 1)
		: static_cast<uint32_t>(pointIndexWithinGuide);

	uint32_t removeIndex = targetGuide.vertexStartIndex + removeOffset;
	uint32_t totalActivePoints = GetCPUActiveGuideCount();

	// 削除位置以降の頂点データを1つ前へシフト
	for (uint32_t i = removeIndex; i < totalActivePoints - 1; ++i) {
		points[i] = points[i + 1];
	}

	// 対象ガイドの頂点数を減算
	targetGuide.vertexCount--;

	// 後続ガイドの開始オフセットを-1更新
	for (uint32_t g = guideIndex + 1; g < totalGuideCount; ++g) {
		if (guideInfos[g].vertexCount > 0) {
			guideInfos[g].vertexStartIndex--;
		}
	}

	// GPU更新通知
	RequestNotifyUpdate();
	MarkGuideTopologyDirty();
	return true;
}

uint32_t Hair::GetCPUActiveGuideCount() {
	// 構造が変わっている場合のみ再計算する
	if (isGuideTopologyDirty_) {
		RecalculateActiveVertexCount();
		isGuideTopologyDirty_ = false;
	}
	return cachedActiveVertexCount_;
}

void Hair::RecalculateActiveVertexCount() {
	uint32_t totalVertices = 0;

	if (guideInfoBuffer_) {
		// バッファからデータを取り出して集計
		auto* mappedData = static_cast<const GuideCurve::GuideInfo*>(guideInfoBuffer_->GetMappedData());
		const uint32_t numElements = guideInfoBuffer_->GetNumElements();

		for (uint32_t i = 0; i < numElements; ++i) {
			if (mappedData[i].vertexCount == 0) {
				break; // 有効なガイドの終端
			}
			totalVertices += mappedData[i].vertexCount;
		}
	}

	cachedActiveVertexCount_ = totalVertices;
}