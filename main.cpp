#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

// First version: the main menu entry point and editor hub.
// Drawing, importing, texture replacement, and project saving will be
// added in later milestones after this base builds on both platforms.

class TextureMakerPopup : public Popup {
protected:
    bool init() {
        if (!Popup::init(300.f, 210.f)) {
            return false;
        }

        this->setTitle("Noctaly's Texture Maker");

        auto subtitle = CCLabelBMFont::create(
            "Choose a workspace",
            "goldFont.fnt"
        );
        subtitle->setScale(0.55f);
        subtitle->setPosition({150.f, 158.f});
        m_mainLayer->addChild(subtitle);

        auto editorLabel = CCLabelBMFont::create(
            "Texture Editor",
            "bigFont.fnt"
        );
        editorLabel->setScale(0.55f);
        editorLabel->setPosition({150.f, 125.f});
        m_mainLayer->addChild(editorLabel);

        auto iconLabel = CCLabelBMFont::create(
            "Icon Maker",
            "bigFont.fnt"
        );
        iconLabel->setScale(0.55f);
        iconLabel->setPosition({150.f, 96.f});
        m_mainLayer->addChild(iconLabel);

        auto packsLabel = CCLabelBMFont::create(
            "Texture Packs",
            "bigFont.fnt"
        );
        packsLabel->setScale(0.55f);
        packsLabel->setPosition({150.f, 67.f});
        m_mainLayer->addChild(packsLabel);

        auto status = CCLabelBMFont::create(
            "Editor foundation - more tools coming",
            "chatFont.fnt"
        );
        status->setScale(0.38f);
        status->setPosition({150.f, 30.f});
        m_mainLayer->addChild(status);

        return true;
    }

public:
    static TextureMakerPopup* create() {
        auto ret = new TextureMakerPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

class $modify(NoctalyMenuLayer, MenuLayer) {
    void onOpenTextureMaker(CCObject*) {
        if (auto popup = TextureMakerPopup::create()) {
            popup->show();
        }
    }

    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        auto menu = CCMenu::create();
        menu->setID("noctaly-texture-maker-menu");

        auto label = CCLabelBMFont::create("TM", "goldFont.fnt");
        label->setScale(0.65f);

        auto button = CCMenuItemSpriteExtra::create(
            label,
            this,
            menu_selector(NoctalyMenuLayer::onOpenTextureMaker)
        );
        button->setID("noctaly-texture-maker-button");

        menu->addChild(button);
        menu->setPosition({42.f, 42.f});
        this->addChild(menu, 100);

        return true;
    }
};

$on_mod(Loaded) {
    log::info("Noctaly's Texture Maker loaded!");
}
