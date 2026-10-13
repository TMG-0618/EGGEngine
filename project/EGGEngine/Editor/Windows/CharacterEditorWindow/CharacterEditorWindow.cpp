// CharacterEditorWindow.cpp
#include "CharacterEditorWindow.h"
#ifdef EGG_EDITOR
#include "externals/ImGuizmo/ImGuizmo.h"
#include "externals/imgui/imgui.h"

#include <fstream>
#include <externals/nlohmann/json.hpp>
#include <filesystem>
#include"CharacterDataUtility.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace EGGEngine
{
	void CharacterEditorWindow::Update()
	{
		//現状追加無し
	}

	void CharacterEditorWindow::Draw()
	{
		ImGui::Begin("格ゲーキャラメーカー");

		if (!creationStarted_)
		{
			DrawStartMenu();
		} else
		{
			// 左側
			ImGui::BeginChild("ActionList", ImVec2(380, 335), true);
			DrawActionList();
			ImGui::EndChild();

			ImGui::SameLine();

			// 右側全部
			hitBoxEditor_.Draw(
				character_,
				selectedActionIndex_,
				currentPreviewFrame_);
		}

		ImGui::End();
	}

	void CharacterEditorWindow::DrawStartMenu()
	{
		if (characterFiles_.empty())
		{
			RefreshCharacterList();
		}

		ImGui::Text("格ゲーキャラメーカー");
		ImGui::Separator();

		//------------------------------------
		// 新規作成
		//------------------------------------

		if (ImGui::Button("新規作成"))
		{
			creationStarted_ = true;

			character_.actions.clear();

			const char buttons[] = { 'A', 'B', 'C', 'D' };
			const Stance stances[] = { Stance::Stand, Stance::Crouch, Stance::Jump };

			for (Stance stance : stances)
			{

				ActionData neutral;
				neutral.name = "Neutral"; // 立ち/しゃがみ/ジャンプ共通名。stance切り替えで別々に持たせたい場合は要検討
				neutral.isDefaultButton = true;
				neutral.stance = stance;
				neutral.startupFrames = 1;
				neutral.activeFrames = 1;
				neutral.recoveryFrames = 0;
				neutral.rootKeyframes.push_back(MakeDefaultRootKeyframe());
				neutral.bodyParts = MakeDefaultBodyPartsForStance(stance);
				character_.actions.push_back(neutral);

				for (char b : buttons)
				{
					ActionData a;
					a.name = MakeButtonLabel(stance, b);
					a.isDefaultButton = true;
					a.stance = stance;
					a.rootKeyframes.push_back(MakeDefaultRootKeyframe());
					a.bodyParts = MakeDefaultBodyPartsForStance(stance);

					character_.actions.push_back(a);
				}
			}

			strcpy_s(characterName_, "NewCharacter");
		}

		ImGui::SameLine();

		//------------------------------------
		// キャラ一覧更新
		//------------------------------------

		if (ImGui::Button("更新"))
		{
			RefreshCharacterList();
		}

		ImGui::Separator();

		ImGui::Text("Character一覧");

		//------------------------------------
		// Character一覧
		//------------------------------------

		for (const auto& file : characterFiles_)
		{
			if (ImGui::Selectable(file.c_str()))
			{
				LoadCharacter("resources/Character/" + file);

				std::string name =
					fs::path(file).stem().string();

				strcpy_s(characterName_, name.c_str());

				creationStarted_ = true;
			}
		}
	}

	void CharacterEditorWindow::DrawStartButton()
	{
		if (ImGui::Button("製作開始"))
		{
			creationStarted_ = true;

			const char* defaultButtons[] = { "A", "B", "C", "D" };
			for (auto& b : defaultButtons)
			{
				ActionData a;
				a.rootKeyframes.push_back(MakeDefaultRootKeyframe());
				a.name = b;
				a.isDefaultButton = true;
				character_.actions.push_back(a);
			}
			selectedActionIndex_ = 0;
		}
	}

	void CharacterEditorWindow::DrawActionList()
	{
		// ---- スタンス選択 ----
		static const char* stanceNames[] = { "立ち", "しゃがみ", "ジャンプ" };
		int stanceIdx = (int)selectedStance_;
		if (ImGui::Combo("スタンス", &stanceIdx, stanceNames, IM_ARRAYSIZE(stanceNames)))
		{
			selectedStance_ = (Stance)stanceIdx;
		}

		ImGui::Separator();

		for (int i = 0; i < (int)character_.actions.size(); i++)
		{
			ActionData& a = character_.actions[i];

			// デフォルトボタン(A/2A/JAなど)は選択中スタンスのものだけ表示
			// コマンド技は常時表示
			if (a.isDefaultButton && a.stance != selectedStance_)
				continue;

			ImGui::PushID(i);
			if (ImGui::Selectable(a.name.c_str(), selectedActionIndex_ == i))
				selectedActionIndex_ = i;
			ImGui::PopID();
		}

		ImGui::Separator();

		if (ImGui::Button("コマンド追加", ImVec2(-1, 0)))
			ImGui::OpenPopup("CommandAddPopup");

		DrawCommandAddPopup();

		ImGui::Separator();

		ImGui::InputText("Character Name",
			characterName_,
			IM_ARRAYSIZE(characterName_));

		if (ImGui::Button("Save"))
		{
			std::string path =
				"resources/Character/" +
				std::string(characterName_) +
				".json";

			SaveCharacter(path);
		}

		if (ImGui::Button("Load"))
		{
			LoadCharacter("resources/Character/TestCharacter.json");
		}

		ImGui::Separator();

		DrawReferenceImageSelector();

		ImGui::Separator();

		if (ImGui::Button("スタートメニューに戻る"))
		{
			ReturnToStartMenu();
		}
	}

	void CharacterEditorWindow::DrawCommandAddPopup()
	{
		if (ImGui::BeginPopup("CommandAddPopup"))
		{
			static int patternIdx = 0;
			static int buttonMask = 0;
			const char* patterns[] = { "通常", "波動(↓↘→)", "竜巻(↓↙←)", "昇竜(→↓↘)", "溜め←→", "溜め↓↑" };

			ImGui::Combo("方向入力パターン", &patternIdx, patterns, IM_ARRAYSIZE(patterns));

			ImGui::CheckboxFlags("A", &buttonMask, 1 << 0);
			ImGui::SameLine();
			ImGui::CheckboxFlags("B", &buttonMask, 1 << 1);
			ImGui::SameLine();
			ImGui::CheckboxFlags("C", &buttonMask, 1 << 2);
			ImGui::SameLine();
			ImGui::CheckboxFlags("D", &buttonMask, 1 << 3);

			if (ImGui::Button("追加"))
			{
				PushCharacterUndo();
				ActionData a;
				a.name = std::string(patterns[patternIdx]) + "_技" + std::to_string(character_.actions.size());
				a.pattern = static_cast<ActionData::InputPattern>(patternIdx);
				a.buttonMask = buttonMask;
				a.rootKeyframes.push_back(MakeDefaultRootKeyframe());
				character_.actions.push_back(a);
				selectedActionIndex_ = (int)character_.actions.size() - 1;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	namespace
	{
		bool HitTestBox(const ImVec2& mouse, const ImVec2& rMin, const ImVec2& rMax)
		{
			return mouse.x >= rMin.x && mouse.x <= rMax.x &&
				mouse.y >= rMin.y && mouse.y <= rMax.y;
		}
	}

	void CharacterEditorWindow::ReturnToStartMenu()
	{
		//----------------------------------------
		// 画面状態
		//----------------------------------------
		creationStarted_ = false;

		//----------------------------------------
		// 編集対象
		//----------------------------------------
		character_ = CharacterData{};

		//----------------------------------------
		// 選択状態
		//----------------------------------------
		selectedBoxes_.clear();
		selectedActionIndex_ = -1;
		selectedBoxIndex_ = -1;

		//----------------------------------------
		// プレビュー
		//----------------------------------------
		currentPreviewFrame_ = 0;

		//----------------------------------------
		// Undo / Redo
		//----------------------------------------
		undoStack_.clear();
		redoStack_.clear();

		//----------------------------------------
		// コピー＆貼り付け
		//----------------------------------------
		clipboard_.clear();

		//----------------------------------------
		// ImGuizmo
		//----------------------------------------
		multiDragActive_ = false;
		wasUsingLastFrame_ = false;

		for (float& m : gizmoMatrix_)
		{
			m = 0.0f;
		}

		//----------------------------------------
		// キャラクター名
		//----------------------------------------
		strcpy_s(characterName_, "TestCharacter");

		//----------------------------------------
		// Character一覧更新
		//----------------------------------------
		RefreshCharacterList();
	}


	void CharacterEditorWindow::SaveCharacter(const std::string& path)
	{
		json root;

		root["ActionCount"] = character_.actions.size();

		root["ReferenceImagePath"] = character_.referenceImagePath;
		root["ReferenceImageWidth"] = character_.referenceImageWidth;
		root["ReferenceImageHeight"] = character_.referenceImageHeight;
		root["ReferenceImageOffsetX"] = character_.referenceImageOffsetX;
		root["ReferenceImageOffsetY"] = character_.referenceImageOffsetY;

		json actionsJson = json::array();

		for (const auto& action : character_.actions)
		{
			json jAction;

			jAction["Name"] = action.name;
			jAction["Pattern"] = static_cast<int>(action.pattern);
			jAction["ButtonMask"] = action.buttonMask;

			jAction["Startup"] = action.startupFrames;
			jAction["Active"] = action.activeFrames;
			jAction["Recovery"] = action.recoveryFrames;
			jAction["Damage"] = action.damage;

			jAction["IsDefaultButton"] = action.isDefaultButton;
			jAction["Stance"] = static_cast<int>(action.stance);

			json bodyArray = json::array();

			for (const auto& keyframe : action.rootKeyframes)
			{
				json jKey;

				jKey["Frame"] = keyframe.timeline.frame;

				jKey["Rect"] =
				{
					{"X", keyframe.box.x},
					{"Y", keyframe.box.y},
					{"W", keyframe.box.w},
					{"H", keyframe.box.h}
				};

				bodyArray.push_back(jKey);
			}

			jAction["Body"] = bodyArray;

			//-----------------------------
			// BodyParts
			//-----------------------------
			json bodyPartsArray = json::array();

			for (const auto& part : action.bodyParts)
			{
				json jPart;
				jPart["Name"] = part.name;
				jPart["StartFrame"] = part.entry.startFrame;
				jPart["EndFrame"] = part.entry.endFrame;

				json keyframeArray = json::array();
				for (const auto& keyframe : part.entry.keyframes)
				{
					json jKey;
					jKey["Frame"] = keyframe.timeline.frame;
					jKey["Rect"] =
					{
						{"X", keyframe.box.x},
						{"Y", keyframe.box.y},
						{"W", keyframe.box.w},
						{"H", keyframe.box.h}
					};
					keyframeArray.push_back(jKey);
				}
				jPart["Keyframes"] = keyframeArray;

				bodyPartsArray.push_back(jPart);
			}

			jAction["BodyParts"] = bodyPartsArray;

			//-----------------------------
			// AttackBox
			//-----------------------------
			json attackArray = json::array();

			for (const auto& entry : action.attackBoxKeyframes) 
			{
				json jEntry;

				jEntry["StartFrame"] = entry.startFrame; 
				jEntry["EndFrame"] = entry.endFrame;     

				json keyframeArray = json::array();

				for (const auto& keyframe : entry.keyframes) 
				{
					json jKey;

					jKey["Frame"] = keyframe.timeline.frame;

					jKey["Rect"] =
					{
						{"X", keyframe.box.x},
						{"Y", keyframe.box.y},
						{"W", keyframe.box.w},
						{"H", keyframe.box.h}
					};

					keyframeArray.push_back(jKey);
				}

				jEntry["Keyframes"] = keyframeArray; 

				attackArray.push_back(jEntry);
			}

			jAction["AttackBoxes"] = attackArray;

			//-----------------------------
			// HurtBox
			//-----------------------------
			json hurtArray = json::array();

			for (const auto& entry : action.hurtBoxKeyframes) 
			{
				json jEntry;

				jEntry["StartFrame"] = entry.startFrame; 
				jEntry["EndFrame"] = entry.endFrame;     

				json keyframeArray = json::array();

				for (const auto& keyframe : entry.keyframes) 
				{
					json jKey;

					jKey["Frame"] = keyframe.timeline.frame;

					jKey["Rect"] =
					{
						{"X", keyframe.box.x},
						{"Y", keyframe.box.y},
						{"W", keyframe.box.w},
						{"H", keyframe.box.h}
					};

					keyframeArray.push_back(jKey);
				}

				jEntry["Keyframes"] = keyframeArray;

				hurtArray.push_back(jEntry);
			}

			jAction["HurtBoxes"] = hurtArray;

			//-----------------------------
			// Projectile
			//-----------------------------
			json projectile;

			projectile["Enabled"] = action.projectile.enabled;

			projectile["Box"] =
			{
				{"X", action.projectile.box.x},
				{"Y", action.projectile.box.y},
				{"W", action.projectile.box.w},
				{"H", action.projectile.box.h}
			};

			projectile["Speed"] = action.projectile.speed;
			projectile["Strength"] = action.projectile.strength;
			projectile["HitCount"] = action.projectile.hitCount;

			jAction["Projectile"] = projectile;

			actionsJson.push_back(jAction);
		}

		root["Actions"] = actionsJson;

		std::ofstream file(path);

		if (!file.is_open())
		{
			return;
		}

		file << root.dump(4);

		file.close();
	}

	void CharacterEditorWindow::LoadCharacter(const std::string& path)
	{
		std::ifstream file(path);

		if (!file.is_open())
		{
			return;
		}

		json root;
		file >> root;
		file.close();

		character_.actions.clear();
		character_.referenceImagePath = root.value("ReferenceImagePath", "");
		character_.referenceImageWidth = root.value("ReferenceImageWidth", 200.0f);
		character_.referenceImageHeight = root.value("ReferenceImageHeight", 200.0f);
		character_.referenceImageOffsetX = root.value("ReferenceImageOffsetX", 0.0f);
		character_.referenceImageOffsetY = root.value("ReferenceImageOffsetY", 0.0f);

		if (!root.contains("Actions"))
		{
			return;
		}

		for (const auto& jAction : root["Actions"])
		{
			ActionData action;

			//-----------------------------------
			// 基本情報
			//-----------------------------------

			action.name = jAction.value("Name", "");

			action.pattern =
				static_cast<ActionData::InputPattern>(
					jAction.value("Pattern", 0));

			action.buttonMask =
				jAction.value("ButtonMask", 0);

			action.startupFrames =
				jAction.value("Startup", 0);

			action.activeFrames =
				jAction.value("Active", 0);

			action.recoveryFrames =
				jAction.value("Recovery", 0);

			action.damage =
				jAction.value("Damage", 0);

			action.isDefaultButton =
				jAction.value("IsDefaultButton", false);

			action.stance = static_cast<Stance>(jAction.value("Stance", 0));

			//-----------------------------------
			// Body
			//-----------------------------------

			if (jAction.contains("Body"))
			{
				for (const auto& jKey : jAction["Body"])
				{
					HitboxKeyframe key;

					key.timeline.frame = jKey["Frame"];

					auto rect = jKey["Rect"];

					key.box.x = rect["X"];
					key.box.y = rect["Y"];
					key.box.w = rect["W"];
					key.box.h = rect["H"];

					action.rootKeyframes.push_back(key);
				}
			}

			//-----------------------------------
			// BodyParts
			//-----------------------------------
			if (jAction.contains("BodyParts"))
			{
				for (const auto& jPart : jAction["BodyParts"])
				{
					NamedHitboxEntry part;
					part.name = jPart.value("Name", "");
					part.entry.startFrame = jPart.value("StartFrame", 0);
					part.entry.endFrame = jPart.value("EndFrame", 999);

					if (jPart.contains("Keyframes"))
					{
						for (const auto& jKey : jPart["Keyframes"])
						{
							HitboxKeyframe key;
							key.timeline.frame = jKey["Frame"];
							auto rect = jKey["Rect"];
							key.box.x = rect["X"];
							key.box.y = rect["Y"];
							key.box.w = rect["W"];
							key.box.h = rect["H"];
							part.entry.keyframes.push_back(key);
						}
					}

					action.bodyParts.push_back(part);
				}
			}

			//-----------------------------------
			// AttackBoxes
			//-----------------------------------

			if (jAction.contains("AttackBoxes"))
			{
				for (const auto& jEntry : jAction["AttackBoxes"]) // ← jBox → jEntry
				{
					HitboxEntry entry; // ← vector<HitboxKeyframe> box; から変更

					entry.startFrame = jEntry.value("StartFrame", 0); // ← 追加
					entry.endFrame = jEntry.value("EndFrame", 3);     // ← 追加

					if (jEntry.contains("Keyframes"))
					{
						for (const auto& jKey : jEntry["Keyframes"]) // ← .keyframes配列を読む
						{
							HitboxKeyframe key;

							key.timeline.frame = jKey["Frame"];

							auto rect = jKey["Rect"];

							key.box.x = rect["X"];
							key.box.y = rect["Y"];
							key.box.w = rect["W"];
							key.box.h = rect["H"];

							entry.keyframes.push_back(key); // ← .keyframesに追加
						}
					}

					action.attackBoxKeyframes.push_back(entry); // ← entryごとpush_back
				}
			}

			//-----------------------------------
			// HurtBoxes
			//-----------------------------------

			if (jAction.contains("HurtBoxes"))
			{
				for (const auto& jEntry : jAction["HurtBoxes"]) // ← jBox → jEntry
				{
					HitboxEntry entry;

					entry.startFrame = jEntry.value("StartFrame", 0);
					entry.endFrame = jEntry.value("EndFrame", 999);

					if (jEntry.contains("Keyframes"))
					{
						for (const auto& jKey : jEntry["Keyframes"])
						{
							HitboxKeyframe key;

							key.timeline.frame = jKey["Frame"];

							auto rect = jKey["Rect"];

							key.box.x = rect["X"];
							key.box.y = rect["Y"];
							key.box.w = rect["W"];
							key.box.h = rect["H"];

							entry.keyframes.push_back(key);
						}
					}

					action.hurtBoxKeyframes.push_back(entry);
				}
			}

			//-----------------------------------
			// Projectile
			//-----------------------------------

			if (jAction.contains("Projectile"))
			{
				auto p = jAction["Projectile"];

				action.projectile.enabled =
					p.value("Enabled", false);

				if (p.contains("Box"))
				{
					auto rect = p["Box"];

					action.projectile.box.x = rect["X"];
					action.projectile.box.y = rect["Y"];
					action.projectile.box.w = rect["W"];
					action.projectile.box.h = rect["H"];
				}

				action.projectile.speed =
					p.value("Speed", 10.0f);

				action.projectile.strength =
					p.value("Strength", 1);

				action.projectile.hitCount =
					p.value("HitCount", 1);
			}

			character_.actions.push_back(action);
		}

		selectedBoxes_.clear();

		if (!character_.actions.empty())
		{
			selectedActionIndex_ = 0;
		} else
		{
			selectedActionIndex_ = -1;
		}
	}

	void CharacterEditorWindow::RefreshCharacterList()
	{
		characterFiles_.clear();

		const std::string folder = "resources/Character";

		if (!fs::exists(folder))
			return;

		for (const auto& entry : fs::directory_iterator(folder))
		{
			if (!entry.is_regular_file())
				continue;

			if (entry.path().extension() != ".json")
				continue;

			characterFiles_.push_back(entry.path().filename().string());
		}

		std::sort(characterFiles_.begin(), characterFiles_.end());
	}

	void CharacterEditorWindow::RefreshSelection()
	{
		if (character_.actions.empty())
		{
			selectedActionIndex_ = -1;
			return;
		}

		if (selectedActionIndex_ < 0)
		{
			selectedActionIndex_ = 0;
		}

		if (selectedActionIndex_ >= (int)character_.actions.size())
		{
			selectedActionIndex_ = (int)character_.actions.size() - 1;
		}
	}

	void CharacterEditorWindow::PushCharacterUndo()
	{
		if (undoStack_.size() >= kMaxUndoCount)
		{
			undoStack_.erase(undoStack_.begin());
		}

		undoStack_.push_back({ character_ });
		redoStack_.clear();
	}
	void CharacterEditorWindow::UndoCharacter()
	{
		if (undoStack_.empty())
			return;

		redoStack_.push_back({ character_ });

		character_ = undoStack_.back().character;

		undoStack_.pop_back();

		RefreshSelection();
	}

	void CharacterEditorWindow::RedoCharacter()
	{
		if (redoStack_.empty())
			return;

		undoStack_.push_back({ character_ });
		character_ = redoStack_.back().character;
		redoStack_.pop_back();


		RefreshSelection();
	}
	void CharacterEditorWindow::RefreshCharacterImageList()
	{
		characterImageFiles_.clear();

		const std::string folder = "resources/CharacterImages";
		if (!fs::exists(folder))
			return;

		for (const auto& entry : fs::directory_iterator(folder))
		{
			if (!entry.is_regular_file())
				continue;

			std::string ext = entry.path().extension().string();
			for (auto& c : ext) c = (char)tolower(c);

			if (ext == ".png" || ext == ".jpg" || ext == ".jpeg")
				characterImageFiles_.push_back(entry.path().filename().string());
		}

		std::sort(characterImageFiles_.begin(), characterImageFiles_.end());
	}

	void CharacterEditorWindow::DrawReferenceImageSelector()
	{
		ImGui::Text("参考画像: %s",
			character_.referenceImagePath.empty() ? "(未設定)" : character_.referenceImagePath.c_str());

		if (ImGui::Button("参考画像を選択"))
		{
			RefreshCharacterImageList();
			ImGui::OpenPopup("ReferenceImagePopup");
		}

		if (ImGui::BeginPopup("ReferenceImagePopup"))
		{
			if (characterImageFiles_.empty())
				ImGui::TextDisabled("resources/CharacterImages に画像がありません");

			for (const auto& file : characterImageFiles_)
			{
				if (ImGui::Selectable(file.c_str()))
				{
					character_.referenceImagePath = "resources/CharacterImages/" + file;
					ImGui::CloseCurrentPopup();
				}
			}

			ImGui::Separator();
			if (ImGui::MenuItem("画像を外す"))
			{
				character_.referenceImagePath.clear();
				ImGui::CloseCurrentPopup();
			}

			ImGui::EndPopup();
		}

		if (!character_.referenceImagePath.empty())
		{
			ImGui::SetNextItemWidth(80);
			ImGui::DragFloat("表示幅##refImgW", &character_.referenceImageWidth, 1.0f, 1.0f, 2000.0f);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(80);
			ImGui::DragFloat("表示高さ##refImgH", &character_.referenceImageHeight, 1.0f, 1.0f, 2000.0f);

			ImGui::SetNextItemWidth(80);
			ImGui::DragFloat("横オフセット##refImgX", &character_.referenceImageOffsetX, 1.0f, -500.0f, 500.0f);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(80);
			ImGui::DragFloat("縦オフセット##refImgY", &character_.referenceImageOffsetY, 1.0f, -500.0f, 500.0f);
		}
	}
}


#endif