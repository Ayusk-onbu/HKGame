#include "Player.h"
#include "DrawManager.h"
#include "EventManager.h"
#include "Component/Controller/Controller.h"
#include "Component/State/Movement/Movement.h"
#include "Component/State/Movement/CommonMovementActions.h"
#include "Component/Skinning/SkinningComponent.h"
#include "Component/Status/Status.h"
#include "Component/Physics/ColliderComponent.h"
#include "Component/Physics/RigidBody.h"
#include "Component/Render/RenderComponent.h"
#include "Component/Render/RayTracingComponent.h"
#include "Component/SDF/SDFFunctionComponent.h"
#include "RayTracingManager.h"
#include "FileSystem.h"
#include "Chronos.h"
#include "DataBindingHub.h"
#include "MyGui.h"
#include "../../../../UsefulTool/EditorManager/Hair/HairEditor.h"

Player::Player() {
	//controller_ = std::make_unique<PlayerController>();
}

void Player::Initialize(Fngine* fngine, bool isHair) {
	DynamicObject::Initialize(fngine, "Naira", "ulthimaSky");

	transform_.SetTranslation({ 0.0f,1.4f,-7.0f });
	transform_.SetRotation({ 0.0f,180.0f,0.0f });

	if (CameraSystem::GetInstance()->GetActiveCameraName() == "DebugCamera") {
		auto* camera = CameraSystem::GetInstance()->GetActiveCamera();

		// 注視点をプレイヤーの視線先に設定（既存処理）
		camera->SetTargetPos(GetHeadPos());
		camera->SetRadius(0.8f);

		// プレイヤーの「後ろ向き」ベクトルからカメラの水平角 phi を算出
		Vector3 forward = transform_.GetForwardVector();
		Vector3 back = { forward.x, 0.0f, forward.z };

		// atan2(z, x) でラジアンを求め、度数法に変換してセット
		float phiRad = std::atan2(back.z, back.x);
		float phiDeg = Rad2Deg(phiRad);
		camera->SetPhi(phiDeg);
	}

	// =========================================================
	// 脳みそ (ControllerComponent) ➔ プレイヤー操作を代入
	// =========================================================
	auto* ctrl = AddComponent<ControllerComponent>();
	ctrl->SetController(std::make_unique<PlayerController>(), "PlayerController");

	// =========================================================
	// 足腰 (MovementComponent) ➔ プレイヤー用のアクションを構築
	// =========================================================
	auto* moveComp = AddComponent<MovementComponent>();
	auto idle = moveComp->AddAction<IdleMovementAction>();
	idle->SetAnimName("Naira_Idle");
	auto walk = moveComp->AddAction<WalkMovementAction>();
	walk->SetAnimName("Armature|mixamo.com|Layer0 Retarget");
	moveComp->AddAction<AirMovementAction>();
	auto jump = moveComp->AddAction<JumpMovementAction>(9.0f); // ジャンプ力: 9.0f
	jump->SetAnimName("Armature|mixamo.com|Layer0 Retarget.001",false);

	// =========================================================
	// 物理 ＆ ステータスコンポーネント
	// =========================================================
	auto* rb = AddComponent<RigidBody>();
	rb->SetBodyType(BodyType::Kinematic); // キャラクター物理
	rb->SetUseGravity(true);
	if (isHair == false) {
		rb->SetUseGravity(false);
	}

	auto* status = AddComponent<StatusComponent>();
	status->SetBaseStats(1000.0f, 100.0f, 50.0f, 6.0f); // HP, ATK, DEF, Speed

	// =========================================================
	// スキニング (SkinningComponent) ➔ 自動アニメーション
	// =========================================================
	auto* skinning = AddComponent<SkinningComponent>();
	if (skinning->Setup(fngine, "Naira")) {
		// デフォルト待機アニメーションを再生
		skinning->PlayAnimation("Naira_Idle", true);
	}

	auto* render = AddComponent<RenderComponent>();
	render->SetModelFromName("plane");
	auto provider = render->SetProvider<CharacterRenderProvider>();
	provider->SetMelaninScale(0.0f);
	provider->SetBllodScale(0.0f);
	provider->SetRoughnessScale(0.47f);
	provider->SetSSSScale(0.0f);	

	auto* sdfComp = AddComponent<SDFFunctionComponent>();
	sdfComp->Initialize();
	sdfComp->LoadFromFile("Assets/Data/SDFFunction/syumi.json");

	auto* rtComp = AddComponent<RayTracingComponent>();
	rtComp->SetColor(Vector4(1.0f, 1.0f, 1.0f, 1.0f));

	// =========================================================
	// 当たり判定 (ColliderComponent)
	// =========================================================
	auto* col = AddComponent<ColliderComponent>();
	col->SetLayer("Player");
	col->SetTargetLayers({ "Enemy", "StaticMap" });

	auto collider = col->CreateCollider<BVHCollider>();
	collider->SetModelName("Naira_Collision");

	SetName("Player");

	EventManager::GetInstance()->RegisterAction(
		EVENTCATEGORY::EFFECT, 0, this, &Player::MakeHitEffect
	);
	EventManager::GetInstance()->BindEventToTag(GAMEEVENTID::OnPlayerAttack, EVENTCATEGORY::EFFECT, 0);

	/*EventManager::GetInstance()->RegisterAction(
		EVENTCATEGORY::UI, 0, this, &Player::SetHeadPosToCameraTarget
	);
	EventManager::GetInstance()->BindEventToTag(GAMEEVENTID::HairEditor, EVENTCATEGORY::UI, 0);*/

	transform_.LocalToWorld();

	hair_ = std::make_unique<Hair>();
	hair_->SetMatrix(GetHeadMatrix());
	
	if (isHair) {
		Strands::HairSaveData loadedData{};
		if (!FileSystem::LoadFromFile("Assets/Data/Hair/compVer3.json", loadedData)) {
			std::cerr << "[Hair::Load] Failed to load JSON file: " << std::endl;
		}
		hair_->Initialize(fngine, true, loadedData);
	}
	else {
		hair_->Initialize(fngine, false, {});
	}
}

void Player::Update(float deltaTime) {
	SetHeadPosToCameraTarget();

	DynamicObject::Update(deltaTime);

	MakeHitEffect();

	for (auto& effect : hitEffect_) {
		// エフェクトの更新
		effect.currentTime += deltaTime;
		effect.color.w = 1.0f - (effect.currentTime / effect.lifeTime); // 徐々に透明にする

		/*DrawManager::GetInstance()->GetBox()->AddInstance({
			effect.transform,
			effect.color
		});*/
	}

	hitEffect_.erase(std::remove_if(hitEffect_.begin(), hitEffect_.end(),
		[](const HitEffectInfo& effect) { return effect.currentTime >= effect.lifeTime; }),
		hitEffect_.end());

#pragma region otamesi
	//auto* gui = MyGui::GetInstance();
	//auto* logMgr = LogManager::GetInstance();

	//static int currentTab = 0;
	//static float bgAlpha = 0.25f;

	//MyGuiTheme prevTheme = gui->GetTheme();
	//MyGuiTheme ffxiv = prevTheme;
	//ffxiv.windowBgTop = { 0.03f, 0.04f, 0.06f, bgAlpha };
	//ffxiv.windowBgBottom = { 0.02f, 0.03f, 0.05f, bgAlpha + 0.15f };
	//ffxiv.windowBorder = { 0.55f, 0.50f, 0.38f, bgAlpha + 0.20f };
	//ffxiv.textOutlineWidth = 0.08f;
	//gui->SetTheme(ffxiv);

	//const Vector2 defaultPos = { 20.0f, 450.0f };
	//const float windowWidth = 520.0f;
	//const float tabBarHeight = 38.0f;

	//// NoMove を外す（タブの空きスペースをドラッグして移動可能）
	//bool tabHovered = false;
	//Vector2 currentTabPos = defaultPos;

	//if (gui->BeginWindow("Log_Tabs", defaultPos, windowWidth, 0.0f, MyGuiWindowFlags::NoTitleBar, tabBarHeight)) {
	//	tabHovered = gui->IsWindowHovered();
	//	currentTabPos = gui->GetWindowPos(); // ← ドラッグ後の最新座標を取得

	//	const char* tabs[] = { "General", "Info", "Warn", "Error", "DebugInfo"};
	//	for (int i = 0; i < 5; ++i) {
	//		if (i > 0) gui->SameLine(0.0f, 4.0f);
	//		if (gui->Button(tabs[i], { 72.0f, 22.0f })) currentTab = i;
	//	}
	//	gui->SameLine(0.0f, 70.0f);
	//	if (gui->Button("Clear", { 56.0f, 22.0f })) logMgr->Clear();
	//}
	//gui->EndWindow();

	//// 上段の座標に追従させる（下段単体では動かないよう NoMove を維持）
	//Vector2 bodyPos = { currentTabPos.x, currentTabPos.y + tabBarHeight - 1.0f };
	//if (gui->BeginWindow("Log_Body", bodyPos, windowWidth, 0.0f, MyGuiWindowFlags::NoTitleBar | MyGuiWindowFlags::NoMove, 210.0f)) {
	//	gui->SetWindowPos(bodyPos); // ← 毎フレーム上段の真下にピタッと合わせる
	//	// タブかログのどちらかにカーソルが乗っていれば背景を濃くする
	//	float targetAlpha = (tabHovered || gui->IsWindowHovered()) ? 0.72f : 0.20f;
	//	bgAlpha += (targetAlpha - bgAlpha) * 0.15f;

	//	std::vector<std::pair<std::string, Vector4>> displayLines;
	//	for (const auto& entry : logMgr->GetLogs()) {
	//		if (currentTab == 1 && entry.level != LogLevel::Info) continue;
	//		if (currentTab == 2 && entry.level != LogLevel::Warning) continue;
	//		if (currentTab == 3 && entry.level != LogLevel::Error) continue;
	//		if (currentTab == 4 && entry.level != LogLevel::DebugInfo) continue;

	//		Vector4 col = { 0.94f, 0.94f, 0.94f, 1.0f };
	//		if (entry.level == LogLevel::Warning) col = { 1.00f, 0.85f, 0.35f, 1.0f };
	//		if (entry.level == LogLevel::Error)   col = { 1.00f, 0.38f, 0.38f, 1.0f };
	//		if (entry.level == LogLevel::DebugInfo) col = { 0.5f, 0.5f, 0.5f, 1.0f };

	//		displayLines.emplace_back("[" + entry.timestamp + "] " + entry.message, col);
	//	}

	//	gui->TextLinesClipped(displayLines);
	//	gui->SetScrollToBottom(true);
	//}
	//gui->EndWindow();

	//gui->SetTheme(prevTheme);
#pragma endregion
}

void Player::Draw() {
	DynamicObject::Draw();

	if (hair_) {
		if (CameraSystem::GetInstance()->GetActiveCameraName() == "GameCamera") {
			auto* camera = CameraSystem::GetInstance()->GetActiveCamera();

			// 注視点をプレイヤーの視線先に設定（既存処理）
			camera->SetTargetPos(GetEyeFrontPosition());
			camera->SetRadius(6.0f);

			// プレイヤーの「後ろ向き」ベクトルからカメラの水平角 phi を算出
			Vector3 forward = transform_.GetForwardVector();
			Vector3 back = { -forward.x, 0.0f, -forward.z };

			// atan2(z, x) でラジアンを求め、度数法に変換してセット
			float phiRad = std::atan2(back.z, back.x);
			float phiDeg = Rad2Deg(phiRad);
			camera->SetPhi(phiDeg);
		}

		hair_->Update(1.0f / 60.0f, GetHeadMatrix());

		RayTracingManager::GetInstance()->RegisterHairInstance(
			hair_->GetAABBBufferGPUAddress(),
			hair_->GetFlatVertexBufferResource(),
			hair_->GetAABBCount(),
			Matrix4x4::Make::Identity(),
			Vector4(0.2f, 0.2f, 0.2f, 1.0f)
		);
	}
}

void Player::MakeHitEffect() {
	hitEffectCoolTimer_ -= 1.0f / 60.0f;
	if (hitEffectCoolTimer_ > 0.0f)return;
	auto rand = RandomUtils::GetInstance();

	Vector3 headPos = GetHeadPos();

	for (int i = 0; i < 8; ++i) {
		HitEffectInfo info;
		info.transform.Initialize();
		//info.transform.SetScale({});
		info.transform.SetRotation({ ((float)rand->GetHighRandom().GetInt(0,360)),180.0f, ((float)rand->GetHighRandom().GetInt(0,360)) });
		//info.transform.SetTranslation({ obj_->worldTransform_.GetWorldPos().x,obj_->worldTransform_.GetWorldPos().y + 0.2f,obj_->worldTransform_.GetWorldPos().z });
		info.transform.LocalToWorld();
		info.lifeTime = 1.0f;
		info.currentTime = 0.0f;
		info.color = Vector4(1.0f, 0.0f, 0.0f, 1.0f);
		hitEffect_.push_back(info);
	}
	hitEffectCoolTimer_ = 0.2f;
}

Matrix4x4 Player::GetHeadMatrix()const {
	if (auto* skinning = GetComponent<SkinningComponent>()) {
		// "Head" ボーンのワールド行列を取得（skeletonSpaceMatrix * キャラクターのワールド行列）
		if (auto headWorldMatOpt = skinning->GetJointWorldMatrix("Head")) {
			return *headWorldMatOpt;
		}
	}

	// スキニングコンポーネントがない、またはHeadボーンが見つからない場合のフォールバック（自身のワールド行列）
	return transform_.GetMatWorld();
}

Vector3 Player::GetHeadPos()const {
	if (auto* skinning = GetComponent<SkinningComponent>()) {
		// "Head" ボーンのワールド座標を取得
		if (auto posOpt = skinning->GetJointWorldPosition("Head")) {
			return *posOpt + Vector3(0.0f, 0.075f, 0.0f);
		}
	}
	// フォールバック（トランスフォームから補正）
	Vector3 headPos = transform_.GetTranslation() + Vector3(0.0f, 1.5f, 0.0f);
	return headPos;
}

void Player::SetHeadPosToCameraTarget() {
	auto headPos = GetHeadPos();
	CameraSystem::GetInstance()->GetActiveCamera()->SetTargetPos(headPos);
}

void Player::TakeDamage() {
	//status_.TakeDamage(5.0f, Element::Fire);

	//EventManager::GetInstance()->FireEvent(GAMEEVENTID::PlayerTakeDamage);
}

Vector3 Player::GetEyeFrontPosition()const {
	Vector3 front = transform_.GetForwardVector() * 3.0f;
	Vector3 rightOffset = transform_.GetRightVector() * 0.5f;
	Vector3 heightOffset = { 0.0f, 1.3f, 0.0f };

	return transform_.GetTranslation() + front + rightOffset + heightOffset;
}