
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/async.hpp>

#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

struct TextureLayer {
    std::string name;
    CCSprite* sprite = nullptr;
    bool visible = true;
    float rotation = 0.f;
    float opacity = 1.f;
};

class TextureMakerPopup : public Popup {
protected:
    std::vector<TextureLayer> m_layers;

    int m_selectedLayer = 0;
    int m_imageCount = 0;
    int m_shapeIndex = 0;
    int m_shapeColor = 0;
    int m_outlineColor = 8;

    float m_outlineThickness = 3.f;

    bool m_innerOutline = true;
    bool m_outerOutline = true;

    CCNode* m_preview = nullptr;
    CCDrawNode* m_shapeDraw = nullptr;
    CCDrawNode* m_outerDraw = nullptr;

    const std::vector<std::string> m_shapeNames = {
        "Circle",
        "Square",
        "Rounded Square",
        "Triangle",
        "Pentagon",
        "Hexagon",
        "Star"
    };

    std::vector<ccColor4F> m_colors = {
        ccc4f(0.55f, 0.15f, 0.85f, 1.f),
        ccc4f(0.1f, 0.45f, 1.f, 1.f),
        ccc4f(1.f, 0.2f, 0.25f, 1.f),
        ccc4f(0.1f, 0.85f, 0.4f, 1.f),
        ccc4f(1.f, 0.75f, 0.1f, 1.f),
        ccc4f(1.f, 0.35f, 0.7f, 1.f),
        ccc4f(0.1f, 0.9f, 0.9f, 1.f),
        ccc4f(0.9f, 0.9f, 0.9f, 1.f),
        ccc4f(0.12f, 0.12f, 0.16f, 1.f)
    };

    float clampColor(float value) {
        return std::max(0.f, std::min(1.f, value));
    }

    std::vector<CCPoint> createShapePoints(
        int shape,
        float scale = 1.f
    ) {
        std::vector<CCPoint> points;

        const float radius = 42.f * scale;
        const float pi = 3.14159265f;

        if (shape == 0) {
            for (int i = 0; i < 40; i++) {
                float angle = 2.f * pi * i / 40.f;

                points.push_back({
                    std::cos(angle) * radius,
                    std::sin(angle) * radius
                });
            }
        }
        else if (shape == 2) {
            const float corner = 14.f * scale;
            const float half = radius;

            CCPoint centers[] = {
                {half - corner, half - corner},
                {-half + corner, half - corner},
                {-half + corner, -half + corner},
                {half - corner, -half + corner}
            };

            for (int c = 0; c < 4; c++) {
                for (int i = 0; i <= 5; i++) {
                    float angle =
                        (i / 5.f) * (pi / 2.f) +
                        c * (pi / 2.f);

                    points.push_back({
                        centers[c].x + std::cos(angle) * corner,
                        centers[c].y + std::sin(angle) * corner
                    });
                }
            }
        }
        else {
            int count = 4;

            if (shape == 1) count = 4;
            if (shape == 3) count = 3;
            if (shape == 4) count = 5;
            if (shape == 5) count = 6;
            if (shape == 6) count = 10;

            for (int i = 0; i < count; i++) {
                float angle =
                    -pi / 2.f + (2.f * pi * i / count);

                float r = radius;

                if (shape == 6 && i % 2 == 1) {
                    r *= 0.45f;
                }

                points.push_back({
                    std::cos(angle) * r,
                    std::sin(angle) * r
                });
            }
        }

        return points;
    }

    void refreshShape() {
        if (!m_preview) return;

        if (m_shapeDraw) {
            m_preview->removeChild(m_shapeDraw, true);
            m_shapeDraw = nullptr;
        }

        if (m_outerDraw) {
            m_preview->removeChild(m_outerDraw, true);
            m_outerDraw = nullptr;
        }

        auto points = createShapePoints(m_shapeIndex);

        auto fill = m_colors[m_shapeColor];
        auto outline = m_colors[m_outlineColor];

        if (m_outerOutline) {
            auto outerPoints = createShapePoints(
                m_shapeIndex,
                1.15f
            );

            m_outerDraw = CCDrawNode::create();

            if (m_outerDraw) {
                m_outerDraw->drawPolygon(
                    outerPoints.data(),
                    outerPoints.size(),
                    ccc4f(0.f, 0.f, 0.f, 0.f),
                    m_outlineThickness,
                    outline
                );

                m_outerDraw->setPosition({270.f, 140.f});
                m_preview->addChild(m_outerDraw, 1);
            }
        }

        m_shapeDraw = CCDrawNode::create();

        if (m_shapeDraw) {
            m_shapeDraw->drawPolygon(
                points.data(),
                points.size(),
                fill,
                m_innerOutline ? m_outlineThickness : 0.f,
                outline
            );

            m_shapeDraw->setPosition({270.f, 140.f});
            m_preview->addChild(m_shapeDraw, 2);
        }

        refreshShapeLabel();
    }

    void refreshShapeLabel() {
        m_mainLayer->removeChildByTag(3001, true);

        std::string text =
            "Shape: " + m_shapeNames[m_shapeIndex];

        auto label = CCLabelBMFont::create(
            text.c_str(),
            "goldFont.fnt"
        );

        label->setScale(0.45f);
        label->setPosition({270.f, 205.f});
        label->setTag(3001);

        m_mainLayer->addChild(label);
    }

    void refreshSelectedLayer() {
        if (m_layers.empty()) return;

        auto& layer = m_layers[m_selectedLayer];

        if (layer.sprite) {
            layer.sprite->setRotation(layer.rotation);

            layer.sprite->setOpacity(
                static_cast<GLubyte>(
                    clampColor(layer.opacity) * 255.f
                )
            );

            layer.sprite->setVisible(layer.visible);
        }
    }

    void refreshLayers() {
        m_mainLayer->removeChildByTag(2001, true);

        auto list = CCNode::create();
        list->setTag(2001);

        auto title = CCLabelBMFont::create(
            "LAYERS",
            "goldFont.fnt"
        );

        title->setScale(0.45f);
        title->setPosition({85.f, 175.f});
        list->addChild(title);

        auto layerMenu = CCMenu::create();
        layerMenu->setPosition({0.f, 0.f});

        for (int i = 0; i < (int)m_layers.size(); i++) {
            auto const& layer = m_layers[i];

            std::string text =
                (i == m_selectedLayer ? "> " : "  ") +
                layer.name +
                (layer.visible ? " [ON]" : " [OFF]");

            auto label = CCLabelBMFont::create(
                text.c_str(),
                "chatFont.fnt"
            );

            label->setScale(0.34f);

            auto item = CCMenuItemSpriteExtra::create(
                label,
                this,
                menu_selector(TextureMakerPopup::onSelectLayer)
            );

            item->setTag(i);
            item->setAnchorPoint({0.f, 0.5f});
            item->setPosition({
                22.f,
                150.f - (i * 16.f)
            });

            layerMenu->addChild(item);
        }

        list->addChild(layerMenu);
        m_mainLayer->addChild(list);

        refreshLayerInfo();
    }

    void refreshLayerInfo() {
        m_mainLayer->removeChildByTag(3002, true);

        if (m_layers.empty()) return;

        auto const& layer = m_layers[m_selectedLayer];

        std::string info =
            "Rotation: " +
            std::to_string((int)layer.rotation) +
            "  Opacity: " +
            std::to_string((int)(layer.opacity * 100.f)) +
            "%";

        auto label = CCLabelBMFont::create(
            info.c_str(),
            "chatFont.fnt"
        );

        label->setScale(0.34f);
        label->setPosition({270.f, 42.f});
        label->setTag(3002);

        m_mainLayer->addChild(label);
    }

    void updateLayerOrder() {
        for (int i = 0; i < (int)m_layers.size(); i++) {
            if (m_layers[i].sprite) {
                m_layers[i].sprite->setZOrder(i + 3);
            }
        }
    }

    void adjustColor(int channel, float amount) {
        auto& color = m_colors[m_shapeColor];

        if (channel == 0) {
            color.r = clampColor(color.r + amount);
        }
        else if (channel == 1) {
            color.g = clampColor(color.g + amount);
        }
        else if (channel == 2) {
            color.b = clampColor(color.b + amount);
        }

        refreshShape();
    }

    void onSelectLayer(CCObject* sender) {
        int index = sender->getTag();

        if (index < 0 || index >= (int)m_layers.size()) {
            return;
        }

        m_selectedLayer = index;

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

                            sprite->setPosition({270.f, 140.f});

                            float width =
                                sprite->getContentSize().width;

                            float height =
                                sprite->getContentSize().height;

                            if (width > 0 && height > 0) {
                                sprite->setScale(
                                    std::min(
                                        65.f / width,
                                        65.f / height
                                    )
                                );
                            }

                            TextureLayer layer;

                            layer.name =
                                "Image " +
                                std::to_string(m_imageCount);

                            layer.sprite = sprite;
                            layer.visible = true;
                            layer.rotation = 0.f;
                            layer.opacity = 1.f;

                            m_layers.push_back(layer);

                            m_preview->addChild(
                                sprite,
                                (int)m_layers.size() + 3
                            );

                            m_selectedLayer =
                                (int)m_layers.size() - 1;

                            updateLayerOrder();
                            refreshLayers();
                        }
                        else {
                            FLAlertLayer::create(
                                "Import Failed",
                                "Couldn't load this PNG.",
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

    void onNextShape(CCObject*) {
        m_shapeIndex++;

        if (m_shapeIndex >= (int)m_shapeNames.size()) {
            m_shapeIndex = 0;
        }

        refreshShape();
    }

    void onPreviousShape(CCObject*) {
        m_shapeIndex--;

        if (m_shapeIndex < 0) {
            m_shapeIndex = (int)m_shapeNames.size() - 1;
        }

        refreshShape();
    }

    void onNextShapeColor(CCObject*) {
        m_shapeColor++;

        if (m_shapeColor >= (int)m_colors.size()) {
            m_shapeColor = 0;
        }

        refreshShape();
    }

    void onNextOutlineColor(CCObject*) {
        m_outlineColor++;

        if (m_outlineColor >= (int)m_colors.size()) {
            m_outlineColor = 0;
        }

        refreshShape();
    }

    void onRedUp(CCObject*) {
        adjustColor(0, 0.05f);
    }

    void onRedDown(CCObject*) {
        adjustColor(0, -0.05f);
    }

    void onGreenUp(CCObject*) {
        adjustColor(1, 0.05f);
    }

    void onGreenDown(CCObject*) {
        adjustColor(1, -0.05f);
    }

    void onBlueUp(CCObject*) {
        adjustColor(2, 0.05f);
    }

    void onBlueDown(CCObject*) {
        adjustColor(2, -0.05f);
    }

    void onThicker(CCObject*) {
        m_outlineThickness =
            std::min(12.f, m_outlineThickness + 1.f);

        refreshShape();
    }

    void onThinner(CCObject*) {
        m_outlineThickness =
            std::max(0.f, m_outlineThickness - 1.f);

        refreshShape();
    }

    void onToggleInner(CCObject*) {
        m_innerOutline = !m_innerOutline;
        refreshShape();
    }

    void onToggleOuter(CCObject*) {
        m_outerOutline = !m_outerOutline;
        refreshShape();
    }

    void onRotateLeft(CCObject*) {
        if (m_layers.empty()) return;

        m_layers[m_selectedLayer].rotation -= 15.f;

        refreshSelectedLayer();
        refreshLayerInfo();
    }

    void onRotateRight(CCObject*) {
        if (m_layers.empty()) return;

        m_layers[m_selectedLayer].rotation += 15.f;

        refreshSelectedLayer();
        refreshLayerInfo();
    }

    void onOpacityDown(CCObject*) {
        if (m_layers.empty()) return;

        auto& opacity = m_layers[m_selectedLayer].opacity;

        opacity = clampColor(opacity - 0.1f);

        refreshSelectedLayer();
        refreshLayerInfo();
    }

    void onOpacityUp(CCObject*) {
        if (m_layers.empty()) return;

        auto& opacity = m_layers[m_selectedLayer].opacity;

        opacity = clampColor(opacity + 0.1f);

        refreshSelectedLayer();
        refreshLayerInfo();
    }

    void onAddLayer(CCObject*) {
        TextureLayer layer;

        layer.name =
            "New Layer " +
            std::to_string(m_layers.size());

        m_layers.push_back(layer);

        m_selectedLayer = (int)m_layers.size() - 1;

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

        if (layer.sprite) {
            layer.sprite->setVisible(layer.visible);
        }

        refreshLayers();
    }

    void onDeleteLayer(CCObject*) {
        if (m_layers.empty()) return;

        auto& layer = m_layers[m_selectedLayer];

        if (layer.sprite) {
            m_preview->removeChild(layer.sprite, true);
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

    void onMoveLayerUp(CCObject*) {
        if (m_selectedLayer <= 0) return;

        std::swap(
            m_layers[m_selectedLayer],
            m_layers[m_selectedLayer - 1]
        );

        m_selectedLayer--;

        updateLayerOrder();
        refreshLayers();
    }

    void onMoveLayerDown(CCObject*) {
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

    bool init() {
        if (!Popup::init(420.f, 360.f)) {
            return false;
        }

        this->setTitle("Noctaly's Texture Maker");

        TextureLayer background;
        background.name = "Background";

        m_layers.push_back(background);

        auto subtitle = CCLabelBMFont::create(
            "Shape and Button Editor",
            "goldFont.fnt"
        );

        subtitle->setScale(0.5f);
        subtitle->setPosition({210.f, 290.f});
        m_mainLayer->addChild(subtitle);

        m_preview = CCNode::create();
        m_mainLayer->addChild(m_preview);

        auto previewLabel = CCLabelBMFont::create(
            "PREVIEW",
            "bigFont.fnt"
        );

        previewLabel->setScale(0.4f);
        previewLabel->setPosition({270.f, 220.f});
        m_preview->addChild(previewLabel);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        auto addButton = [&](
            const char* text,
            SEL_MenuHandler callback,
            float x,
            float y
        ) {
            auto label = CCLabelBMFont::create(
                text,
                "goldFont.fnt"
            );

            label->setScale(0.34f);

            auto button = CCMenuItemSpriteExtra::create(
                label,
                this,
                callback
            );

            button->setPosition({x, y});
            menu->addChild(button);
        };

        addButton("Previous Shape",
            menu_selector(TextureMakerPopup::onPreviousShape),
            105.f, 245.f);

        addButton("Next Shape",
            menu_selector(TextureMakerPopup::onNextShape),
            315.f, 245.f);

        addButton("Shape Color",
            menu_selector(TextureMakerPopup::onNextShapeColor),
            105.f, 215.f);

        addButton("Outline Color",
            menu_selector(TextureMakerPopup::onNextOutlineColor),
            315.f, 215.f);

        addButton("Thinner",
            menu_selector(TextureMakerPopup::onThinner),
            105.f, 185.f);

        addButton("Thicker",
            menu_selector(TextureMakerPopup::onThicker),
            315.f, 185.f);

        addButton("Inner Outline",
            menu_selector(TextureMakerPopup::onToggleInner),
            105.f, 155.f);

        addButton("Outer Outline",
            menu_selector(TextureMakerPopup::onToggleOuter),
            315.f, 155.f);

        addButton("Import PNG",
            menu_selector(TextureMakerPopup::onImportImage),
            105.f, 115.f);

        addButton("+ Layer",
            menu_selector(TextureMakerPopup::onAddLayer),
            315.f, 115.f);

        addButton("Previous Layer",
            menu_selector(TextureMakerPopup::onPreviousLayer),
            105.f, 85.f);

        addButton("Next Layer",
            menu_selector(TextureMakerPopup::onNextLayer),
            315.f, 85.f);

        addButton("Hide / Show",
            menu_selector(TextureMakerPopup::onToggleVisibility),
            105.f, 55.f);

        addButton("Delete Layer",
            menu_selector(TextureMakerPopup::onDeleteLayer),
            315.f, 55.f);

        addButton("Layer Up",
            menu_selector(TextureMakerPopup::onMoveLayerUp),
            105.f, 25.f);

        addButton("Layer Down",
            menu_selector(TextureMakerPopup::onMoveLayerDown),
            315.f, 25.f);

        
        // RGB controls
        addButton("R-",
            menu_selector(TextureMakerPopup::onRedDown),
            205.f, 185.f);

        addButton("R+",
            menu_selector(TextureMakerPopup::onRedUp),
            245.f, 185.f);

        addButton("G-",
            menu_selector(TextureMakerPopup::onGreenDown),
            205.f, 155.f);

        addButton("G+",
            menu_selector(TextureMakerPopup::onGreenUp),
            245.f, 155.f);

        addButton("B-",
            menu_selector(TextureMakerPopup::onBlueDown),
            205.f, 125.f);

        addButton("B+",
            menu_selector(TextureMakerPopup::onBlueUp),
            245.f, 125.f);

        // Rotation
        addButton("Rotate -",
            menu_selector(TextureMakerPopup::onRotateLeft),
            205.f, 85.f);

        addButton("Rotate +",
            menu_selector(TextureMakerPopup::onRotateRight),
            245.f, 85.f);

        // Opacity
        addButton("Opacity -",
            menu_selector(TextureMakerPopup::onOpacityDown),
            205.f, 55.f);

        addButton("Opacity +",
            menu_selector(TextureMakerPopup::onOpacityUp),
            245.f, 55.f);

        m_mainLayer->addChild(menu);

        refreshLayers();
        refreshShape();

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
