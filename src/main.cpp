
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <vector>
#include <string>

using namespace geode::prelude;

class TextureMakerPopup : public Popup {
protected:
    std::vector<std::string> m_layers = {
        "Background"
    };

    int m_selectedLayer = 0;
    bool m_innerOutline = true;
    bool m_outerOutline = true;

    void refreshLayers() {
        m_mainLayer->removeChildByTag(2001, true);

        auto list = CCNode::create();
        list->setTag(2001);

        auto title = CCLabelBMFont::create(
            "LAYERS",
            "goldFont.fnt"
        );
        title->setScale(0.45f);
        title->setPosition({75.f, 145.f});
        list->addChild(title);

        for (int i = 0; i < (int)m_layers.size(); i++) {
            std::string text =
                (i == m_selectedLayer ? "> " : "  ") +
                m_layers[i];

            auto label = CCLabelBMFont::create(
                text.c_str(),
                "chatFont.fnt"
            );

            label->setScale(0.42f);
            label->setAnchorPoint({0.f, 0.5f});
            label->setPosition({
                25.f,
                120.f - (i * 19.f)
            });

            list->addChild(label);
        }

        m_mainLayer->addChild(list);
    }

    void refreshOutlineText() {
        m_mainLayer->removeChildByTag(2002, true);

        std::string text =
            std::string("Inner Outline: ") +
            (m_innerOutline ? "ON" : "OFF") +
            "   Outer Outline: " +
            (m_outerOutline ? "ON" : "OFF");

        auto label = CCLabelBMFont::create(
            text.c_str(),
            "chatFont.fnt"
        );

        label->setScale(0.38f);
        label->setPosition({150.f, 35.f});
        label->setTag(2002);

        m_mainLayer->addChild(label);
    }

    void onAddLayer(CCObject*) {
        m_layers.push_back(
            "New Layer " + std::to_string(m_layers.size())
        );

        m_selectedLayer = (int)m_layers.size() - 1;
        refreshLayers();
    }

    void onSelectNext(CCObject*) {
        if (m_layers.empty()) return;

        m_selectedLayer++;
        if (m_selectedLayer >= (int)m_layers.size()) {
            m_selectedLayer = 0;
        }

        refreshLayers();
    }

    void onMoveUp(CCObject*) {
        if (m_selectedLayer <= 0) return;

        std::swap(
            m_layers[m_selectedLayer],
            m_layers[m_selectedLayer - 1]
        );

        m_selectedLayer--;
        refreshLayers();
    }

    void onMoveDown(CCObject*) {
        if (m_selectedLayer >= (int)m_layers.size() - 1) return;

        std::swap(
            m_layers[m_selectedLayer],
            m_layers[m_selectedLayer + 1]
        );

        m_selectedLayer++;
        refreshLayers();
    }

    void onToggleInner(CCObject*) {
        m_innerOutline = !m_innerOutline;
        refreshOutlineText();
    }

    void onToggleOuter(CCObject*) {
        m_outerOutline = !m_outerOutline;
        refreshOutlineText();
    }

    bool init() {
        if (!Popup::init(320.f, 250.f)) {
            return false;
        }

        this->setTitle("Noctaly's Texture Maker");

        auto subtitle = CCLabelBMFont::create(
            "Button Editor",
            "goldFont.fnt"
        );
        subtitle->setScale(0.5f);
        subtitle->setPosition({160.f, 185.f});
        m_mainLayer->addChild(subtitle);

        auto preview = CCLabelBMFont::create(
            "[ BUTTON PREVIEW ]",
            "bigFont.fnt"
        );
        preview->setScale(0.45f);
        preview->setPosition({215.f, 125.f});
        m_mainLayer->addChild(preview);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        auto addButton = [&](const char* text,
            SEL_MenuHandler callback,
            float x,
            float y) {

            auto label = CCLabelBMFont::create(
                text,
                "goldFont.fnt"
            );
            label->setScale(0.38f);

            auto button = CCMenuItemSpriteExtra::create(
                label,
                this,
                callback
            );

            button->setPosition({x, y});
            menu->addChild(button);
        };

        addButton("+ Add Layer",
            menu_selector(TextureMakerPopup::onAddLayer),
            80.f, 95.f);

        addButton("Select Next",
            menu_selector(TextureMakerPopup::onSelectNext),
            220.f, 95.f);

        addButton("Move Up",
            menu_selector(TextureMakerPopup::onMoveUp),
            80.f, 70.f);

        addButton("Move Down",
            menu_selector(TextureMakerPopup::onMoveDown),
            220.f, 70.f);

        addButton("Toggle Inner",
            menu_selector(TextureMakerPopup::onToggleInner),
            80.f, 15.f);

        addButton("Toggle Outer",
            menu_selector(TextureMakerPopup::onToggleOuter),
            220.f, 15.f);

        m_mainLayer->addChild(menu);

        refreshLayers();
        refreshOutlineText();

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

        auto label = CCLabelBMFont::create(
            "TM",
            "goldFont.fnt"
        );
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
