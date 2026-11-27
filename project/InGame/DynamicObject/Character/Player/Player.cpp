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
#include "MyGui.h"
#include "../../../../UsefulTool/EditorManager/Hair/HairEditor.h"

Player::Player() {
	//controller_ = std::make_unique<PlayerController>();
}

void Player::Initialize(Fngine* fngine) {
	DynamicObject::Initialize(fngine, "Naira", "ulthimaSky");
	transform_.set_.Translation({ 0.0f,1.4f,-7.0f });

	auto* render = AddComponent<RenderComponent>();
	render->SetModelFromName("plane");
	auto provider = render->SetProvider<CharacterRenderProvider>();
	provider->SetMelaninScale(0.07f);
	provider->SetBllodScale(0.26f);
	provider->SetRoughnessScale(0.47f);

	// =========================================================
	// 脳みそ (ControllerComponent) ➔ プレイヤー操作を代入
	// =========================================================
	auto* ctrl = AddComponent<ControllerComponent>();
	ctrl->SetController(std::make_unique<PlayerController>(), "PlayerController");

	// =========================================================
	// 足腰 (MovementComponent) ➔ プレイヤー用のアクションを構築
	// =========================================================
	auto* moveComp = AddComponent<MovementComponent>();
	moveComp->AddAction<IdleMovementAction>();
	moveComp->AddAction<WalkMovementAction>();
	moveComp->AddAction<AirMovementAction>();
	moveComp->AddAction<JumpMovementAction>(9.0f); // ジャンプ力: 9.0f

	// =========================================================
	// 物理 ＆ ステータスコンポーネント
	// =========================================================
	auto* rb = AddComponent<RigidBody>();
	rb->SetBodyType(BodyType::Kinematic); // キャラクター物理
	rb->SetUseGravity(true);

	auto* status = AddComponent<StatusComponent>();
	status->SetBaseStats(1000.0f, 100.0f, 50.0f, 6.0f); // HP, ATK, DEF, Speed

	// =========================================================
	// スキニング (SkinningComponent) ➔ 自動アニメーション
	// =========================================================
	auto* skinning = AddComponent<SkinningComponent>();
	if (skinning->Setup(fngine, "Naira_ExportTest")) {
		// デフォルト待機アニメーションを再生
		skinning->PlayAnimation("Armature|mixamo.com|Layer0 Retarget", true);
	}

	// =========================================================
	// 当たり判定 (ColliderComponent)
	// =========================================================
	auto* col = AddComponent<ColliderComponent>();
	col->SetLayer("Player");
	col->SetTargetLayers({ "Enemy", "StaticMap" });

	auto collider = col->CreateCollider<BVHCollider>();
	collider->SetModelName("BoneOctahedron");

	auto* rtComp = AddComponent<RayTracingComponent>();
	rtComp->SetColor(Vector4(1.0f, 1.0f, 1.0f, 1.0f));

	auto* sdfComp = AddComponent<SDFFunctionComponent>();
	sdfComp->Initialize();
	sdfComp->LoadFromFile("Assets/Data/SDFFunction/syumi.json");

	EventManager::GetInstance()->RegisterAction(
		EVENTCATEGORY::EFFECT, 0, this, &Player::MakeHitEffect
	);
	EventManager::GetInstance()->BindEventToTag(GAMEEVENTID::OnPlayerAttack, EVENTCATEGORY::EFFECT, 0);

	EventManager::GetInstance()->RegisterAction(
		EVENTCATEGORY::UI, 0, this, &Player::SetHeadPosToCameraTarget
	);
	EventManager::GetInstance()->BindEventToTag(GAMEEVENTID::HairEditor, EVENTCATEGORY::UI, 0);

	transform_.LocalToWorld();

	hair_ = std::make_unique<Hair>();
	hair_->SetMatrix(GetHeadMatrix());
	
	Strands::HairSaveData loadedData{};
	if (!FileSystem::LoadFromFile("Assets/Data/Hair/compVer3.json", loadedData)) {
		std::cerr << "[Hair::Load] Failed to load JSON file: "<< std::endl;
	}
	hair_->Initialize(fngine, true, loadedData);
	//hair_->Initialize(fngine, false, {});

	auto editorMgr = EditorManager::GetInstance();
	auto* hairEditor = editorMgr->CreateEditor<HairGuideEditor>(hair_.get());
}

void Player::Update(float deltaTime) {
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

	// この処理はここに書きたくない
	/*CameraSystem::GetInstance()->GetActiveCamera()->SetTargetPos(
		{ obj_->worldTransform_.get_.Translation().x,obj_->worldTransform_.get_.Translation().y + 1.0f ,obj_->worldTransform_.get_.Translation().z }
	);*/
	//SetHeadPosToCameraTarget();

	TextDrawStyle style{};
	style.color = { 1.0f, 1.0f, 1.0f, 1.0f };        // 白文字
	style.outlineColor = { 0.1f, 0.1f, 0.2f, 1.0f }; // 濃紺の縁取り
	style.outlineWidth = 0.2f;                       // 縁取りの太さ

	// サイズを 24.0f に変えても 160.0f に拡大しても、角までクッキリ描画されます
	DrawManager::GetInstance()->GetTextDrawer()->DrawText2D(
		"Hello World!",
		{ 100.0f, 100.0f },
		32.0f,
		style
	);

	DrawManager::GetInstance()->GetTextDrawer()->DrawText2D(
		"△(´Д｀)こんにちは世界",
		{ 100.0f, 364.0f },
		32.0f,
		style
	);


	auto* textDrawer = DrawManager::GetInstance()->GetTextDrawer();

	style.color = { 1.0f, 0.95f, 0.3f, 1.0f };
	style.outlineColor = { 0.1f, 0.1f, 0.1f, 1.0f };
	style.outlineWidth = 0.12f;

	// 画面座標 (400, 200) を中心に -15度（約 -0.26 rad）傾けて描画
	float angleRad = Deg2Rad(15.0f);
	textDrawer->DrawText2D("CRITICAL HIT!", { 200.0f, 200.0f }, 56.0f, style,angleRad,TextAlign::Left);

	WorldTransform signTransform;
	signTransform.Initialize(); // エンジンの初期化手順に合わせて作成
	signTransform.set_.Translation({ 0.0f, 2.5f, 5.0f });
	signTransform.set_.Rotation({ 0.0f, 0.4f, -0.1f }); // 3D空間で斜めに傾ける
	signTransform.LocalToWorld();

	// ワールド単位で高さ 0.8m の文字として 3D 空間に配置
	textDrawer->DrawText3D("AREA 01 : ENTRANCE", signTransform, 0.8f, style, TextAlign::Center);

	auto* quad = DrawManager::GetInstance()->GetQuadDrawer();
	auto* text = DrawManager::GetInstance()->GetTextDrawer();

	// --- どこでも好きな場所で ImGui 感覚で書ける（Releaseビルドでもそのまま動く！） ---
	static float moveSpeed = 5.0f;
	static bool enableShadow = true;
	static float windowAngle = 0.0f;

	if (MyGui::GetInstance()->BeginWindow("Engine Debug (Release OK)", { 40.0f, 40.0f }, 320.0f, windowAngle)) {
		MyGui::GetInstance()->Text("MTSDF + RoundedQuad GUI");
		MyGui::GetInstance()->Separator();

		MyGui::GetInstance()->SliderFloat("Move Speed", &moveSpeed, 0.0f, 20.0f);
		MyGui::GetInstance()->SliderFloat("Window Tilt", &windowAngle, -0.4f, 0.4f); // ★ウィンドウ自体を斜めに傾ける実験！
		MyGui::GetInstance()->Checkbox("Drop Shadow", &enableShadow);

		MyGui::GetInstance()->ProgressBar(moveSpeed / 20.0f, "Speed Gauge");

		if (MyGui::GetInstance()->Button("Reset Parameters")) {
			moveSpeed = 5.0f;
			windowAngle = 0.0f;
			enableShadow = true;
		}
	}
	MyGui::GetInstance()->EndWindow();

	WorldTransform panelTransform_;
	panelTransform_.Initialize();
	panelTransform_.set_.Translation({ 0.0f, 1.5f, -14.0f });
	panelTransform_.set_.Rotation({ 0.0f, 0.35f, -0.08f }); // 3D空間で斜めに傾ける
	panelTransform_.LocalToWorld();

	// 毎フレームの更新処理：
	static float power = 0.5f;
	static bool doorOpen = false;

	if (MyGui::GetInstance()->BeginWindow3D("3D Control Terminal", panelTransform_, 320.0f, 0.005f)) {
		MyGui::GetInstance()->Text("World Space Interactive UI");
		MyGui::GetInstance()->Separator();
		MyGui::GetInstance()->SliderFloat("Output", &power, 0.0f, 1.0f);
		MyGui::GetInstance()->Checkbox("Unlock Gate", &doorOpen);
		if (MyGui::GetInstance()->Button("Activate")) {
			// 3D空間のパネル上のボタンをクリックしたときの処理！
		}
	}
	MyGui::GetInstance()->EndWindow();

	MyGui::GetInstance()->SetTheme(MyGuiTheme::Japanese(TextureManager::GetInstance()->GetTextureSrvIndexByName("Legends_Ground")));

	if (MyGui::GetInstance()->BeginWindow("壱ノ巻：装備変更", { 60.0f, 60.0f }, 320.0f)) {
		MyGui::GetInstance()->Image(TextureManager::GetInstance()->GetTextureSrvIndexByName("Legends_Ground"), { 0.0f,0.0f });
		MyGui::GetInstance()->Text("主武器：備前長船");
		MyGui::GetInstance()->Separator();
		MyGui::GetInstance()->ProgressBar(0.75f, "霊力 75 / 100");
		if (MyGui::GetInstance()->Button("奥義発動")) {
			// ...
		}
		if (MyGui::GetInstance()->ImageButton("必殺", TextureManager::GetInstance()->GetTextureSrvIndexByName("Legends_Ground"))) {
			LogManager::GetInstance()->AddLog("Super Attack");
			LogManager::GetInstance()->AddLog("Super Error",LogLevel::Error);
			LogManager::GetInstance()->AddLog("Ultra Error", LogLevel::Warning);
		}
		if (MyGui::GetInstance()->ImageButton("Save", TextureManager::GetInstance()->GetTextureSrvIndexByName("bullet"))) {
			LogManager::GetInstance()->AddLogFormat("プレイヤーの座標 x:{}, y:{}", 1.0f, 1.0f);
		}
	}
	MyGui::GetInstance()->EndWindow();

	// タイトルバーなし ＋ 外枠なし ＋ 移動不可
	auto hudFlags = MyGuiWindowFlags::NoTitleBar | MyGuiWindowFlags::NoBorder | MyGuiWindowFlags::NoMove;
	static float playerHpRatio = 1.0f;
	static float playerMpRatio = 1.0f;

	if (MyGui::GetInstance()->BeginWindow("PlayerHUD", { 30.0f, 620.0f }, 280.0f, 0.0f, hudFlags)) {
		MyGui::GetInstance()->ProgressBar(playerHpRatio, "HP");
		MyGui::GetInstance()->ProgressBar(playerMpRatio, "MP");
	}
	MyGui::GetInstance()->EndWindow();

#pragma region otamesi
	auto* gui = MyGui::GetInstance();
	auto* logMgr = LogManager::GetInstance();

	static int currentTab = 0;
	static float bgAlpha = 0.25f;

	MyGuiTheme prevTheme = gui->GetTheme();
	MyGuiTheme ffxiv = prevTheme;
	ffxiv.windowBgTop = { 0.03f, 0.04f, 0.06f, bgAlpha };
	ffxiv.windowBgBottom = { 0.02f, 0.03f, 0.05f, bgAlpha + 0.15f };
	ffxiv.windowBorder = { 0.55f, 0.50f, 0.38f, bgAlpha + 0.20f };
	ffxiv.textOutlineWidth = 0.08f;
	gui->SetTheme(ffxiv);

	const Vector2 defaultPos = { 20.0f, 450.0f };
	const float windowWidth = 520.0f;
	const float tabBarHeight = 38.0f;

	// ① 上段：NoMove を外す（タブの空きスペースをドラッグして移動可能）
	bool tabHovered = false;
	Vector2 currentTabPos = defaultPos;

	if (gui->BeginWindow("Log_Tabs", defaultPos, windowWidth, 0.0f, MyGuiWindowFlags::NoTitleBar, tabBarHeight)) {
		tabHovered = gui->IsWindowHovered();
		currentTabPos = gui->GetWindowPos(); // ← ドラッグ後の最新座標を取得

		const char* tabs[] = { "General", "Info", "Warn", "Error" };
		for (int i = 0; i < 4; ++i) {
			if (i > 0) gui->SameLine(0.0f, 4.0f);
			if (gui->Button(tabs[i], { 72.0f, 22.0f })) currentTab = i;
		}
		gui->SameLine(0.0f, 120.0f);
		if (gui->Button("Clear", { 56.0f, 22.0f })) logMgr->Clear();
	}
	gui->EndWindow();

	// ② 下段：上段の座標に追従させる（下段単体では動かないよう NoMove を維持）
	Vector2 bodyPos = { currentTabPos.x, currentTabPos.y + tabBarHeight - 1.0f };
	if (gui->BeginWindow("Log_Body", bodyPos, windowWidth, 0.0f, MyGuiWindowFlags::NoTitleBar | MyGuiWindowFlags::NoMove, 210.0f)) {
		gui->SetWindowPos(bodyPos); // ← 毎フレーム上段の真下にピタッと合わせる
		// タブかログのどちらかにカーソルが乗っていれば背景を濃くする
		float targetAlpha = (tabHovered || gui->IsWindowHovered()) ? 0.72f : 0.20f;
		bgAlpha += (targetAlpha - bgAlpha) * 0.15f;

		std::vector<std::pair<std::string, Vector4>> displayLines;
		for (const auto& entry : logMgr->GetLogs()) {
			if (currentTab == 1 && entry.level != LogLevel::Info) continue;
			if (currentTab == 2 && entry.level != LogLevel::Warning) continue;
			if (currentTab == 3 && entry.level != LogLevel::Error) continue;

			Vector4 col = { 0.94f, 0.94f, 0.94f, 1.0f };
			if (entry.level == LogLevel::Warning) col = { 1.00f, 0.85f, 0.35f, 1.0f };
			if (entry.level == LogLevel::Error)   col = { 1.00f, 0.38f, 0.38f, 1.0f };

			displayLines.emplace_back("[" + entry.timestamp + "] " + entry.message, col);
		}

		gui->TextLinesClipped(displayLines);
		gui->SetScrollToBottom(true);
	}
	gui->EndWindow();

	gui->SetTheme(prevTheme);
#pragma endregion
}

void Player::Draw() {
	//obj_->LocalToWorld();
	DynamicObject::Draw();

	if (hair_) {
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
		//info.transform.set_.Scale({});
		info.transform.set_.Rotation({ ((float)rand->GetHighRandom().GetInt(0,360)),180.0f, ((float)rand->GetHighRandom().GetInt(0,360)) });
		//info.transform.set_.Translation({ obj_->worldTransform_.GetWorldPos().x,obj_->worldTransform_.GetWorldPos().y + 0.2f,obj_->worldTransform_.GetWorldPos().z });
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
	return transform_.mat_;
}

Vector3 Player::GetHeadPos()const {
	if (auto* skinning = GetComponent<SkinningComponent>()) {
		// "Head" ボーンのワールド座標を取得
		if (auto posOpt = skinning->GetJointWorldPosition("Head")) {
			return *posOpt + Vector3(0.0f, 0.075f, 0.0f);
		}
	}
	// フォールバック（トランスフォームから補正）
	Vector3 headPos = transform_.transform_.translation_ + Vector3(0.0f, 1.5f, 0.0f);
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