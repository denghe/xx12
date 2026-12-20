#pragma once

namespace xx {

	// for game scene logic
	struct SceneBase {
		Shared<Node> ui;
		virtual ~SceneBase() = default;
		virtual void Update() {};
		virtual void Draw() {
			if (ui) GameBase::instance->DrawNode(ui);
		};
		virtual void OnResize(bool modeChanged_) {
			if (ui) ui->Resize(GameBase::instance->scale);
		};
		virtual void OnFocus(bool focused_) {};
		virtual void OnMouseWheel(double xoffset, double yoffset) {};
	};

	// add scene support
	struct GameBaseEx : GameBase {
		xx::Shared<xx::SceneBase> scene, oldScene;

		void OnResize(bool modeChanged_) override {
			if (scene) scene->OnResize(modeChanged_);
		}

		template<typename T>
		xx::Shared<T>& MakeScene() {
			oldScene = std::move(scene);
			scene = xx::MakeShared<T>();
			return (xx::Shared<T>&)scene;
		}

		template<typename T>
		void SwitchScene() {
			delayUpdates.Emplace([this] {
				uiHandler.Reset();
				MakeScene<T>()->Init();
				oldScene.Reset();
			});
		}
	};

}
