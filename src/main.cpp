
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/async.hpp>
#include <vector>
#include <string>
#include <algorithm>

using namespace geode::prelude;

struct TextureLayer {
    std::string name;
    CCSprite* sprite = nullptr;
    bool visible = true;
};

class TextureMakerPopup : public Popup {
protected:
    std::vector<TextureLayer> m_layers;
    int m_selectedLayer = 0;
    int m_imageCount = 0;

    bool m_innerOutline = true;
    bool m_outerOutline = true;

    CCNode* m_preview = nullptr;

    void refreshLayers() {
        m_mainLayer->removeChildByTag(2001, true);

        auto list = CCNode::create();
        list->setTag(2001);

        auto title = CCLabelBMFont::create(
            "LAYERS", "goldFont.fnt"
        );
        title->setScale(0.45f);
        title->setPosition({75.f, 145.f});
        list->addChild(title);

        for (int i = 0; i < (int)m_layers.size(); i++) {
            auto const& layer = m_layers[i];

            std::string text =
                (i == m_selectedLayer ? "> " : "  ") +
                layer.name +
                (layer.visible ? " [ON]" : " [OFF]");

            auto label = CCLabelBMFont::create(
                text.c_str(), "chatFont.fnt"
            );

            label->setScale(0.38f);
            label->setAnchorPoint({0.f, 0.5f});
            label->setPosition({
                20.f,
                120.f - (i * 17.f)
            });

            list->addChild(label);
        }

        m_mainLayer->addChild(list);
    }

    void refreshOutlineText() {
        m_mainLayer->removeChildByTag(2002, true);

        std::string text =
            std::string("Inner: ") +
            (m_innerOutline ? "ON" : "OFF") +
            "   Outer: " +
            (m_outerOutline ? "ON" : "OFF");

        auto label = CCLabelBMFont::create(
            text.c_str(), "chatFont.fnt"
        );

        label->setScale(0.38f);
        label->setPosition({180.f, 35.f});
        label->setTag(2002);

        m_mainLayer->addChild(label);
    }

    void updateLayerOrder() {
        for (int i = 0; i < (int)m_layers.size(); i++) {
            if (m_layers[i].sprite) {
                m_layers[i].sprite->setZOrder(i);
            }
        }
    }

    void updateLayerVisibility() {
        if (m_selectedLayer < 0 ||
            m_selectedLayer >= (int)m_layers.size()) {
            return;
        }

        auto& layer = m_layers[m_selectedLayer];

        if (layer.sprite) {
            layer.sprite->setVisible(layer.visible);
        }

        refreshLayers();
    }

    void onImportImage(CCObject*) {
        geode::utils::file::FilePickOptions options;

        options.filters.push_back({
            "PNG Images",
            {"png"}
        });

        this->retain();

        geode::async::spawn(
            geode::utils::file::pick(
                geode::utils::file::PickMode::OpenFile,
                options
            ),
            [this](geode::utils::file::PickResult result) {
                if (result.isOk()) {
                    auto selected = result.unwrap();

                    if (selected.has_value()) {
                        auto path = selected.value();

                        auto sprite = CCSprite::create(
                            path.string().c_str()
                        );

                        if (sprite) {
                            m_imageCount++;

                            sprite->setPosition({
                                180.f, 130.f
                            });

                            float width =
                                sprite->getContentSize().width;

                            float height =
                                sprite->getContentSize().height;

                            if (width > 0 && height > 0) {
                                float scale = std::min(
                                    85.f / width,
                                    65.f / height
                                );

                                sprite->setScale(scale);
                            }

                            m_layers.push_back({
                                "Image " +
                                std::to_string(m_imageCount),
                                sprite,
                                true
                            });

                            m_preview->addChild(
                                sprite,
                                (int)m_layers.size()
                            );

                            m_selectedLayer =
                                (int)m_layers.size() - 1;

                            updateLayerOrder();
                            refreshLayers();

                            FLAlertLayer::create(
                                "Imported",
                                "Your image was added as a layer.",
                                "OK"
                            )->show();
                        }
                        else {
                            FLAlertLayer::create(
                                "Import Failed",
                                "Geometry Dash couldn't load this PNG.",
                                "OK"
                            )->show();
                        }
                    }
                }
                else {
                    FLAlertLayer::create(
                        "Import Failed",
                        "The file picker returned an error.",
                        "OK"
                    )->show();
                }

                this->release();
            }
        );
    }

    void onAddLayer(CCObject*) {
        m_layers.push_back({
            "New Layer " + std::to_string(m_layers.size()),
            nullptr,
            true
        });

        m_selectedLayer =
            (int)m_layers.size() - 1;

        refreshLayers();
    }

    void onNextLayer(CCObject*) {
        if (m_layers.empty()) return;

        m_selectedLayer++;

        if (m_selectedLayer >= (int)m_layers.size()) {
            m_selectedLayer = 0;
        }

        refreshLayers();
    }

    void onPreviousLayer(CCObject*) {
        if (m_layers.empty()) return;

        m_selectedLayer--;

        if (m_selectedLayer < 0) {
            m_selectedLayer = (int)m_layers.size() - 1;
        }

        refreshLayers();
    }

    void onToggleVisibility(CCObject*) {
        if (m_layers.empty()) return;

        auto& layer = m_layers[m_selectedLayer];

        layer.visible = !layer.visible;

        updateLayerVisibility();
    }

    void onDeleteLayer(CCObject*) {
        if (m_layers.empty()) return;

        auto& layer = m_layers[m_selectedLayer];

        if (layer.sprite) {
            m_preview->removeChild(
                layer.sprite,
                true
            );
        }

        m_layers.erase(
            m_layers.begin() + m_selectedLayer
        );

        if (m_layers.empty()) {
            m_selectedLayer = 0;
        }
        else if (m_selectedLayer >= (int)m_layers.size()) {
            m_selectedLayer = (int)m_layers.size() - 1;
        }

        updateLayerOrder();
        refreshLayers();
    }

    void onMoveUp(CCObject*) {
        if (m_selectedLayer <= 0) return;

        std::swap(
            m_layers[m_selectedLayer],
            m_layers[m_selectedLayer - 1]
        );

        m_selectedLayer--;

        updateLayerOrder();
        refreshLayers();
    }

    void onMoveDown(CCObject*) {
        if (m_selectedLayer >= (int)m_layers.size() - 1)
            return;

        std::swap(
            m_layers[m_selectedLayer],
            m_layers[m_selectedLayer + 1]
        );

        m_selectedLayer++;

        updateLayerOrder();
        refreshLayers();
    }

    void onMoveLeft(CCObject*) {
        if (m_layers.empty()) return;

        auto sprite = m_layers[m_selectedLayer].sprite;
        if (!sprite) return;

        sprite->setPositionX(
            sprite->getPositionX() - 5.f
        );
    }

    void onMoveRight(CCObject*) {
        if (m_layers.empty()) return;

        auto sprite = m_layers[m_selectedLayer].sprite;
        if (!sprite) return;

        sprite->setPositionX(
            sprite->getPositionX() + 5.f
        );
    }

    void onMoveUpImage(CCObject*) {
        if (m_layers.empty()) return;

        auto sprite = m_layers[m_selectedLayer].sprite;
        if (!sprite) return;

        sprite->setPositionY(
            sprite->getPositionY() + 5.f
        );
    }

    void onMoveDownImage(CCObject*) {
        if (m_layers.empty()) return;

        auto sprite = m_layers[m_selectedLayer].sprite;
        if (!sprite) return;

        sprite->setPositionY(
            sprite->getPositionY() - 5.f
        );
    }

    void onScaleUp(CCObject*) {
        if (m_layers.empty()) return;

        auto sprite = m_layers[m_selectedLayer].sprite;
        if (!sprite) return;

        sprite->setScale(
            sprite->getScale() * 1.1f
        );
    }

    void onScaleDown(CCObject*) {
        if (m_layers.empty()) return;

        auto sprite = m_layers[m_selectedLayer].sprite;
        if (!sprite) return;

        sprite->setScale(
            sprite->getScale() / 1.1f
        );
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
        if (!Popup::init(360.f, 300.f)) {
            return false;
        }

        this->setTitle("Noctaly's Texture Maker");

        m_layers.push_back({
            "Background",
            nullptr,
            true
        });

        auto subtitle = CCLabelBMFont::create(
            "Layer Editor", "goldFont.fnt"
        );

        subtitle->setScale(0.5f);
        subtitle->setPosition({180.f, 240.f});
        m_mainLayer->addChild(subtitle);

        m_preview = CCNode::create();
        m_preview->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_preview);

        auto previewLabel = CCLabelBMFont::create(
            "[ PREVIEW ]", "bigFont.fnt"
        );

        previewLabel->setScale(0.4f);
        previewLabel->setPosition({260.f, 155.f});
        m_preview->addChild(previewLabel);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        auto addButton = [&](const char* text,
            SEL_MenuHandler callback,
            float x,
            float y) {

            auto label = CCLabelBMFont::create(
                text, "goldFont.fnt"
            );

            label->setScale(0.36f);

            auto button = CCMenuItemSpriteExtra::create(
                label,
                this,
                callback
            );

            button->setPosition({x, y});
            menu->addChild(button);
        };

        addButton("Import PNG",
            menu_selector(TextureMakerPopup::onImportImage),
            85.f, 205.f);

        addButton("+ Layer",
            menu_selector(TextureMakerPopup::onAddLayer),
            260.f, 205.f);

        addButton("Previous",
            menu_selector(TextureMakerPopup::onPreviousLayer),
            85.f, 175.f);

        addButton("Next",
            menu_selector(TextureMakerPopup::onNextLayer),
            260.f, 175.f);

        addButton("Hide / Show",
            menu_selector(TextureMakerPopup::onToggleVisibility),
            85.f, 145.f);

        addButton("Delete",
            menu_selector(TextureMakerPopup::onDeleteLayer),
            260.f, 145.f);

        addButton("Layer Up",
            menu_selector(TextureMakerPopup::onMoveUp),
            85.f, 115.f);

        addButton("Layer Down",
            menu_selector(TextureMakerPopup::onMoveDown),
            260.f, 115.f);

        addButton("Left",
            menu_selector(TextureMakerPopup::onMoveLeft),
            85.f, 80.f);

        addButton("Right",
            menu_selector(TextureMakerPopup::onMoveRight),
            260.f, 80.f);

        addButton("Image Up",
            menu_selector(TextureMakerPopup::onMoveUpImage),
            85.f, 55.f);

        addButton("Image Down",
            menu_selector(TextureMakerPopup::onMoveDownImage),
            260.f, 55.f);

        addButton("Smaller",
            menu_selector(TextureMakerPopup::onScaleDown),
            85.f, 15.f);

        addButton("Bigger",
            menu_selector(TextureMakerPopup::onScaleUp),
            260.f, 15.f);

        addButton("Inner Outline",
            menu_selector(TextureMakerPopup::onToggleInner),
            85.f, -15.f);

        addButton("Outer Outline",
            menu_selector(TextureMakerPopup::onToggleOuter),
            260.f, -15.f);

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
            "TM", "goldFont.fnt"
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
