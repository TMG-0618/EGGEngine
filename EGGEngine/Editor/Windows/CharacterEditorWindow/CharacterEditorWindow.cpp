// CharacterEditorWindow.cpp
#include "CharacterEditorWindow.h"
#ifdef _DEBUG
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
	void CharacterEditorWindow::Draw()
	{
		ImGui::Begin("格ゲーキャラメーカー");

		if (!creationStarted_)
		{
			DrawStartMenu();
		} else
		{
			// 左側
			ImGui::BeginChild("ActionList", ImVec2(220, 350), true);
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
			// AttackBox
			//-----------------------------
			json attackArray = json::array();

			for (const auto& entry : action.attackBoxKeyframes) // ← attackBox → entry
			{
				json jEntry;

				jEntry["StartFrame"] = entry.startFrame; // ← 追加
				jEntry["EndFrame"] = entry.endFrame;     // ← 追加

				json keyframeArray = json::array();

				for (const auto& keyframe : entry.keyframes) // ← .keyframes を追加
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

				jEntry["Keyframes"] = keyframeArray; // ← 名前を"Keyframes"に（配列の直置きをやめる）

				attackArray.push_back(jEntry);
			}

			jAction["AttackBoxes"] = attackArray;

			//-----------------------------
			// HurtBox
			//-----------------------------
			json hurtArray = json::array();

			for (const auto& entry : action.hurtBoxKeyframes) // ← hurtBox → entry
			{
				json jEntry;

				jEntry["StartFrame"] = entry.startFrame; // ← 追加
				jEntry["EndFrame"] = entry.endFrame;     // ← 追加

				json keyframeArray = json::array();

				for (const auto& keyframe : entry.keyframes) // ← .keyframes を追加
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
}

#endif